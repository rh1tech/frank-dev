/*
 * frank-dev — the network (see net.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The module has no flow control: what it sends must be taken as it comes.
 * So its UART's interrupt puts every byte into an SRAM ring, emptied into
 * the sockets by net_poll() and, while a program runs, by the guard's 10 ms
 * timer (net_pump_irq): 8 KB is 90 ms at the 921600 baud the link is put to
 * once the module answers (AT+BAUD; 115200 at its start).
 *
 * One AT command at a time. Its reply lines are kept until OK or ERROR; the
 * module's own events come in between and are handled as they arrive:
 * +SRECV:id,n (then n raw bytes, into the socket's buffer), +SCLOSED:id,
 * +WDISCONN, +WCONN:ip, +READY. A program's call waits for its reply (the
 * board serviced meanwhile); joining at boot, from the settings, does not.
 */
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api/prog.h"
#include "board.h"
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "sys/clock.h"
#include "sys/settings.h"
#ifndef FRANK_HOST
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/uart.h"
#endif

#define ESP_BAUD 115200u        /* the module's at its start */
#define ESP_FAST 921600u        /* AT+BAUD then: a 128 kbit/s stream needs more than 115200 gives */
#define RX_BYTES 8192u
#define NSOCK 4
#define SOCK_BUF 65536          /* each socket's received bytes, PSRAM: no flow control, so room for a slow reader */

typedef enum { ST_NONE, ST_RESET, ST_HELLO, ST_BAUD, ST_IDLE, ST_JOIN } state_t;

static state_t state = ST_NONE;
static uint32_t baud = ESP_BAUD;    /* the host side's now */
static uint32_t ask_t0;             /* the AT+VER in flight was sent then */
static bool ntp_due;                /* the boot's join is done and the settings ask for it (net_ntp_due) */
static bool baud_tried;             /* AT+BAUD sent once: a module that refused it stays at ESP_BAUD */
static uint32_t state_t0;
static net_status_t st;
static char last_err[48];

/* the command in flight: its reply lines, done at OK or ERROR */
static bool busy, done, failed, prompt;
static char reply[1024];
static int reply_n;

typedef struct {
    bool open, closed, prog;    /* prog: opened by the running program */
    uint8_t *buf;
    uint32_t head, tail;        /* bytes in: head - tail */
} sock_t;
static sock_t socks[NSOCK];

/* the line being read, or the raw bytes of a +SRECV */
static char line[300], last_line[64];
static int line_n;
static uint32_t rx_total;
static int raw_id = -1, raw_left;

#if !defined(FRANK_HOST) && FRANKDEV_HAS_ESP
#define ESP_UART uart1
/* received bytes: the UART's interrupt (core 0) puts them here as they come */
static uint8_t rx_buf[RX_BYTES];
static volatile uint32_t rx_head;
static uint32_t rx_tail;

static void __not_in_flash_func(uart_isr)(void) {
    while (uart_is_readable(ESP_UART)) {
        const uint8_t c = (uint8_t)uart_get_hw(ESP_UART)->dr;
        if (rx_head - rx_tail < RX_BYTES) rx_buf[rx_head % RX_BYTES] = c, rx_head++;
    }
}

/* as frank-test's tests_esp.c opens it: UART1, 115200 8N1, no flow control,
 * the pins' UART function (11 on GPIO38/39) */
static void uart_open(void) {
    uart_init(ESP_UART, ESP_BAUD);
    uart_set_format(ESP_UART, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(ESP_UART, false, false);
    uart_set_fifo_enabled(ESP_UART, true);
    gpio_set_function(FRANKDEV_ESP_TX, UART_FUNCSEL_NUM(ESP_UART, FRANKDEV_ESP_TX));
    gpio_set_function(FRANKDEV_ESP_RX, UART_FUNCSEL_NUM(ESP_UART, FRANKDEV_ESP_RX));
    irq_set_exclusive_handler(UART1_IRQ, uart_isr);
    /* above the others (the guard's 10 ms timer runs a program's sound fill):
     * at ESP_FAST the 32-byte FIFO is full in 0.35 ms, and a byte lost puts
     * a +SRECV's count out of step */
    irq_set_priority(UART1_IRQ, PICO_HIGHEST_IRQ_PRIORITY);
    irq_set_enabled(UART1_IRQ, true);
    uart_set_irq_enables(ESP_UART, true, false);
}

static int rx_get(void) {
    if (rx_tail == rx_head) return -1;
    return rx_buf[rx_tail++ % RX_BYTES];
}

static void set_baud(uint32_t b) {
    uart_tx_wait_blocking(ESP_UART);
    uart_set_baudrate(ESP_UART, b);
    baud = b;
}

static void tx(const void *p, int n) { uart_write_blocking(ESP_UART, p, (size_t)n); }

/* no reset: the PGA's RST reaches GPIO36 only through solder jumper JP4, and
 * frank-test never pulses it; a module that is up answers AT */
static void module_reset(void) {}
#elif !defined(FRANK_HOST)
/* a board without the ESP-01: no module answers */
static void uart_open(void) {}
static int rx_get(void) { return -1; }
static void set_baud(uint32_t b) { baud = b; }
static void tx(const void *p, int n) { (void)p, (void)n; }
static void module_reset(void) {}
#else
/* the desktop build: a serial port in FRANKDEV_NETCARD (a USB adapter with
 * an ESP-01S, or frank-react's tools/netcard-emu --pty), else no module */
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
static int fd = -1;

static void uart_open(void) {
    const char *dev = getenv("FRANKDEV_NETCARD");
    if (!dev || !*dev) return;
    fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return;
    struct termios t;
    if (tcgetattr(fd, &t) == 0) {
        cfmakeraw(&t);
        cfsetspeed(&t, ESP_BAUD);
        tcsetattr(fd, TCSANOW, &t);
    }
}

static int rx_get(void) {
    unsigned char c;
    return fd >= 0 && read(fd, &c, 1) == 1 ? c : -1;
}

static void set_baud(uint32_t b) { baud = b; }   /* (a pty: any speed) */

static void tx(const void *p, int n) {
    const unsigned char *b = p;
    while (fd >= 0 && n > 0) {
        const ssize_t w = write(fd, b, (size_t)n);
        if (w > 0) b += w, n -= (int)w;
        else usleep(1000);
    }
}

static void module_reset(void) {}
#endif

static void txs(const char *s) { tx(s, (int)strlen(s)); }

/* ---- the module's lines ---- */

static void sock_put(int id, uint8_t c) {
    sock_t *s = &socks[id];
    if (!s->buf || s->head - s->tail >= SOCK_BUF) return;     /* full: the program is not reading */
    s->buf[s->head++ % SOCK_BUF] = c;
}

static void event_line(const char *l) {
    if (!strncmp(l, "+SRECV:", 7)) {
        int id, n;
        if (sscanf(l + 7, "%d,%d", &id, &n) == 2 && id >= 0 && id < NSOCK && n > 0) raw_id = id, raw_left = n;
        return;
    }
    if (!strncmp(l, "+SCLOSED:", 9)) {
        const int id = atoi(l + 9);
        if (id >= 0 && id < NSOCK) socks[id].closed = true;
        return;
    }
    if (!strcmp(l, "+WDISCONN")) {
        st.wifi = false;
        st.ip[0] = 0;
        return;
    }
    if (!strncmp(l, "+WCONN:", 7)) {
        st.wifi = true;
        snprintf(st.ip, sizeof st.ip, "%.15s", l + 7);
        return;
    }
    if (!strcmp(l, "+READY")) {
        st.ready = true;
        if (state == ST_RESET) state = ST_HELLO, state_t0 = time_us_32();
        return;
    }
    if (!busy) return;
    if (!strcmp(l, "OK") || !strcmp(l, "SEND OK")) {
        done = true;
        return;
    }
    if (!strncmp(l, "ERROR", 5) || !strcmp(l, "SEND FAIL")) {
        snprintf(last_err, sizeof last_err, "%.47s", l[5] == ':' ? l + 6 : l);
        done = failed = true;
        return;
    }
    if (!strcmp(l, ">")) {
        prompt = true;
        return;
    }
    const int n = (int)strlen(l);
    if (reply_n + n + 2 < (int)sizeof reply) {
        memcpy(reply + reply_n, l, (size_t)n);
        reply_n += n;
        reply[reply_n++] = '\n';
        reply[reply_n] = 0;
    }
}

static volatile bool pumping;
static void pump(void) {
    pumping = true;
    int c;
    while ((c = rx_get()) >= 0) {
        rx_total++;
        if (raw_left > 0) {
            sock_put(raw_id, (uint8_t)c);
            if (--raw_left == 0) raw_id = -1;
            continue;
        }
        /* not in a line: CR, and the NUL a pin's switch to the UART leaves (it
         * made "\0OK" of the first answer, which then never ended) */
        if (c == '\r' || (c < 0x20 && c != '\n' && c != '\t')) continue;
        if (c == '\n') {
            line[line_n] = 0;
            if (line_n) snprintf(last_line, sizeof last_line, "%.63s", line), event_line(line);
            line_n = 0;
            continue;
        }
        /* the send prompt comes as ">\r\n", but a bare ">" with a space is seen too */
        if (line_n < (int)sizeof line - 1) line[line_n++] = (char)c;
    }
    pumping = false;
}

/* from the guard's timer while a program runs: the UART's ring emptied into
 * the sockets every 10 ms, so a program busy for a while loses nothing at
 * ESP_FAST (8 KB is 90 ms of it); not when the main thread is in pump() */
void net_pump_irq(void) {
    if (state != ST_NONE && !pumping) pump();
}

/* ---- commands ---- */

static void cmd_start(const char *cmd) {
    busy = true, done = failed = prompt = false;
    reply_n = 0, reply[0] = 0, last_err[0] = 0;
    txs(cmd);
    txs("\r\n");
}

/* until the reply ends (the board kept alive); -1 on ERROR or no answer */
static int cmd_wait(int timeout_ms) {
    const uint32_t t0 = time_us_32();
    while (!done) {
        net_poll();
        frank_watchdog_feed();
        prog_service();
        if (time_us_32() - t0 > (uint32_t)timeout_ms * 1000u) {
            snprintf(last_err, sizeof last_err, "no answer");
            failed = true;
            break;
        }
    }
    busy = false;
    return failed ? -1 : 0;
}

/* the start and the boot's join run on their own: wait for them to end */
static void settle(void) {
    const uint32_t t0 = time_us_32();
    while ((state == ST_RESET || state == ST_HELLO || state == ST_BAUD || state == ST_JOIN) &&
           time_us_32() - t0 < 25000000u) {
        net_poll();
        frank_watchdog_feed();
        prog_service();
    }
}

static int cmd(const char *c, int timeout_ms) {
    settle();
    if (!st.ready) {
        snprintf(last_err, sizeof last_err, "no module");
        return -1;
    }
    cmd_start(c);
    return cmd_wait(timeout_ms);
}

/* the reply line that starts with tag, after it; NULL */
static const char *reply_tag(const char *tag) {
    const char *p = strstr(reply, tag);
    return p ? p + strlen(tag) : NULL;
}

static void parse_wjoin(void) {
    const char *p = reply_tag("+WJOIN:");
    if (!p) return;
    int i = 0;
    while (*p && *p != ',' && *p != '\n' && i < (int)sizeof st.ip - 1) st.ip[i++] = *p++;
    st.ip[i] = 0;
    st.wifi = true;
}

/* ---- the engine ---- */

void net_init(void) {
    for (int i = 0; i < NSOCK; i++) socks[i].buf = frank_psram_malloc(SOCK_BUF);
    uart_open();
    module_reset();
    state = ST_RESET, state_t0 = time_us_32();
}

void net_poll(void) {
    if (state == ST_NONE) return;
    pump();
    const uint32_t now = time_us_32();
    switch (state) {
        case ST_RESET:                          /* +READY, or after a moment ask it */
            if (now - state_t0 > 500000u) {
                cmd_start("AT+VER");            /* a module that is up answers */
                state = ST_HELLO, state_t0 = ask_t0 = now;
            }
            break;
        case ST_HELLO:
            if (!busy) cmd_start("AT+VER"), ask_t0 = now;
            else if (!done && now - ask_t0 > 600000u && now - state_t0 < 8000000u) {
                /* no answer: perhaps a module left at ESP_FAST by the run before a
                 * warm restart; the other speed, and ask again */
                set_baud(baud == ESP_BAUD ? ESP_FAST : ESP_BAUD);
                line_n = 0;
                cmd_start("AT+VER"), ask_t0 = now;
            } else if (done) {
                busy = false;
                if (!failed) {
                    st.ready = true;
                    const char *v = reply_tag("+VER:");
                    if (v) {
                        int i = 0;
                        while (v[i] && v[i] != '\n' && i < (int)sizeof st.version - 1) st.version[i] = v[i], i++;
                        st.version[i] = 0;
                    }
                    if (baud != ESP_FAST && !baud_tried) {
                        baud_tried = true;
                        char c[32];
                        snprintf(c, sizeof c, "AT+BAUD=%u", (unsigned)ESP_FAST);
                        cmd_start(c);
                        state = ST_BAUD, state_t0 = now;
                    } else if (cfg.wifi_ssid[0]) {
                        char c[140];
                        snprintf(c, sizeof c, "AT+WJOIN=%s,%s", cfg.wifi_ssid, cfg.wifi_pass);
                        cmd_start(c);
                        state = ST_JOIN, state_t0 = now;
                    } else {
                        state = ST_IDLE;
                    }
                } else if (now - state_t0 > 8000000u) {
                    state = ST_NONE;            /* nothing answers: no module */
                } else {
                    cmd_start("AT+VER");
                }
            } else if (now - state_t0 > 8000000u) {
                busy = false;
                state = ST_NONE;
            }
            break;
        case ST_BAUD:                           /* its OK at the old speed, then both at the new */
            if (done || now - state_t0 > 2000000u) {
                busy = false;
                if (done && !failed) set_baud(ESP_FAST);
                state = ST_HELLO, state_t0 = now;   /* asked again, at the speed now set */
            }
            break;
        case ST_JOIN:
            if (done || now - state_t0 > 20000000u) {
                if (done && !failed) {
                    parse_wjoin();
                    snprintf(st.ssid, sizeof st.ssid, "%s", cfg.wifi_ssid);
                    if (cfg.ntp_boot) ntp_due = true;   /* (sys_poll does it, outside this) */
                }
                busy = false;
                state = ST_IDLE;
            }
            break;
        default:
            break;
    }
}

const char *net_state_text(void) {
    switch (state) {
        case ST_NONE: return "no module";
        case ST_RESET: case ST_HELLO: case ST_BAUD: return "starting";
        case ST_JOIN: return "joining";
        default: return st.wifi ? "online" : "offline";
    }
}

void net_status(net_status_t *s) {
    if (state == ST_IDLE && !busy && st.ready && cmd("AT+WSTAT", 2000) == 0) {
        const char *p = reply_tag("+WSTAT:");
        if (p && !strncmp(p, "CONNECTED,", 10)) {
            char ssid[33] = "", ip[16] = "";
            int rssi = 0;
            /* status,ssid,ip,mask,gateway,dns,rssi */
            const char *q = p + 10;
            int i = 0;
            while (*q && *q != ',' && i < 32) ssid[i++] = *q++;
            ssid[i] = 0;
            if (*q == ',') q++;
            i = 0;
            while (*q && *q != ',' && i < 15) ip[i++] = *q++;
            ip[i] = 0;
            const char *r = strrchr(p, ',');
            if (r) rssi = atoi(r + 1);
            st.wifi = true;
            snprintf(st.ssid, sizeof st.ssid, "%s", ssid);
            snprintf(st.ip, sizeof st.ip, "%s", ip);
            st.rssi = rssi;
        } else if (p) {
            st.wifi = false;
            st.ip[0] = 0;
        }
    }
    *s = st;
}

void net_cached(net_status_t *s) { *s = st; }

unsigned net_baud(void) { return baud; }

/* ---- the clock from the internet: SNTP (RFC 4330) over a UDP socket ---- */

bool net_ntp_due(void) { return ntp_due && state == ST_IDLE && !busy; }

/* seconds since 1970, UTC; 0 or -1 */
int net_ntp(long long *utc) {
    const int id = net_open(NET_UDP, "pool.ntp.org", 123);
    if (id < 0) return -1;
    uint8_t pkt[48] = {0x1B};       /* LI 0, version 3, mode 3: a client */
    int r = -1;
    for (int tries = 0; tries < 2 && r; tries++) {
        if (net_send(id, pkt, sizeof pkt) != (int)sizeof pkt) break;
        uint8_t in[48];
        int got = 0;
        const uint32_t t0 = time_us_32();
        while (got < 48 && time_us_32() - t0 < 3000000u) {
            const int n = net_recv(id, in + got, 48 - got);
            if (n < 0) break;
            got += n;
            frank_watchdog_feed();
            prog_service();
        }
        if (got == 48 && (in[0] & 7) == 4) {            /* mode 4: the server's answer */
            const uint32_t secs = (uint32_t)in[40] << 24 | (uint32_t)in[41] << 16 | (uint32_t)in[42] << 8 | in[43];
            if (secs) *utc = (long long)secs - 2208988800LL, r = 0;
        }
    }
    net_close(id);
    if (r) snprintf(last_err, sizeof last_err, "no time from pool.ntp.org");
    return r;
}

/* the clock set from it, in the settings' time zone: 0 or -1 */
int net_time_sync(void) {
    ntp_due = false;
    long long utc;
    if (net_ntp(&utc)) return -1;
    return clock_set_utc(utc + (long long)cfg.tz_min * 60) ? 0 : -1;
}

void net_debug(uint32_t *bytes, const char **last) {
    *bytes = rx_total;
    *last = last_line;
}

const char *net_error(void) { return last_err; }

int net_scan(char *out, int cap) {
    if (cmd("AT+WSCAN", 15000)) return -1;
    int o = 0;
    for (const char *p = reply; (p = strstr(p, "+WSCAN:")) != NULL;) {
        p += 7;
        const char *e = strchr(p, '\n');
        const int n = e ? (int)(e - p) : (int)strlen(p);
        if (o + n + 2 > cap) break;
        memcpy(out + o, p, (size_t)n);
        o += n;
        out[o++] = '\n';
        p += n;
    }
    if (cap > 0) out[o < cap ? o : cap - 1] = 0;
    return 0;
}

int net_join(const char *ssid, const char *pass) {
    char c[160];
    snprintf(c, sizeof c, "AT+WJOIN=%s,%s", ssid, pass);
    if (cmd(c, 20000)) return -1;
    parse_wjoin();
    snprintf(st.ssid, sizeof st.ssid, "%s", ssid);
    return 0;
}

int net_quit(void) {
    const int r = cmd("AT+WQUIT", 3000);
    st.wifi = false, st.ip[0] = 0;
    for (int i = 0; i < NSOCK; i++) socks[i].open = false;
    return r;
}

int net_resolve(const char *host, char ip[16]) {
    char c[160];
    snprintf(c, sizeof c, "AT+RESOLVE=%s", host);
    if (cmd(c, 10000)) return -1;
    const char *p = reply_tag("+RESOLVE:");
    if (!p) return -1;
    int i = 0;
    while (p[i] && p[i] != '\n' && i < 15) ip[i] = p[i], i++;
    ip[i] = 0;
    return 0;
}

int net_open(int type, const char *host, int port) {
    int id = -1;
    for (int i = 0; i < NSOCK; i++)
        if (!socks[i].open) { id = i; break; }
    if (id < 0) {
        snprintf(last_err, sizeof last_err, "no free socket");
        return -1;
    }
    static const char *const types[] = {"TCP", "TLS", "UDP"};
    if (type < 0 || type > 2) return -1;
    char c[200];
    snprintf(c, sizeof c, "AT+SOPEN=%d,%s,%s,%d", id, types[type], host, port);
    sock_t *s = &socks[id];
    s->head = s->tail = 0, s->closed = false;
    if (cmd(c, type == NET_TLS ? 20000 : 10000)) return -1;
    s->open = true, s->prog = prog_running();
    return id;
}

int net_send(int id, const void *buf, int n) {
    if (id < 0 || id >= NSOCK || !socks[id].open || socks[id].closed) return -1;
    const uint8_t *p = buf;
    int sent = 0;
    while (sent < n) {
        const int k = n - sent > 1024 ? 1024 : n - sent;
        char c[32];
        snprintf(c, sizeof c, "AT+SSEND=%d,%d", id, k);
        if (!st.ready) return -1;
        cmd_start(c);
        const uint32_t t0 = time_us_32();
        while (!prompt && !done && time_us_32() - t0 < 5000000u) net_poll(), frank_watchdog_feed();
        if (!prompt) {
            busy = false;
            return sent ? sent : -1;
        }
        tx(p + sent, k);
        if (cmd_wait(10000)) return sent ? sent : -1;
        sent += k;
    }
    return sent;
}

int net_recv(int id, void *buf, int n) {
    if (id < 0 || id >= NSOCK || !socks[id].open) return -1;
    net_poll();
    sock_t *s = &socks[id];
    int k = 0;
    uint8_t *d = buf;
    while (k < n && s->tail != s->head) d[k++] = s->buf[s->tail++ % SOCK_BUF];
    if (!k && s->closed) return -1;
    return k;
}

int net_avail(int id) {
    if (id < 0 || id >= NSOCK || !socks[id].open) return -1;
    net_poll();
    const sock_t *s = &socks[id];
    if (s->head != s->tail) return (int)(s->head - s->tail);
    return s->closed ? -1 : 0;
}

int net_close(int id) {
    if (id < 0 || id >= NSOCK || !socks[id].open) return -1;
    char c[24];
    snprintf(c, sizeof c, "AT+SCLOSE=%d", id);
    const int r = socks[id].closed ? 0 : cmd(c, 3000);
    socks[id].open = false;
    return r;
}

void net_prog_end(void) {
    for (int i = 0; i < NSOCK; i++)
        if (socks[i].open && socks[i].prog) net_close(i);
}
