/*
 * frank-dev — the network: the ESP-01S with frank-netcard's AT firmware
 * (frank-netcard/README.md) on UART1, GPIO38/39 (board.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

void net_init(void);        /* at boot: the module reset; it answers later */
void net_poll(void);        /* from sys_poll: the module's lines and data */
void net_pump_irq(void);    /* the guard's timer: the UART's bytes into the sockets */

typedef struct {
    bool ready;             /* the module answered (+READY) */
    bool wifi;              /* joined */
    char ssid[33], ip[16];
    int rssi;
    char version[32];       /* +VER */
} net_status_t;
void net_status(net_status_t *s);         /* asks the module (blocks briefly) */
void net_cached(net_status_t *s);         /* what is known, without asking */
void net_debug(uint32_t *bytes, const char **last);   /* bytes from the module, its last line */
unsigned net_baud(void);    /* the link's speed now */
/* the clock from the internet (SNTP, pool.ntp.org): UTC seconds since 1970 */
int net_ntp(long long *utc);
int net_time_sync(void);    /* the clock set in the settings' time zone: 0 or -1 */
bool net_ntp_due(void);     /* the boot's sync waits (settings: [time] ntp = yes) */
const char *net_state_text(void);   /* "no module", "starting", "offline", "joining", "online" */

/* blocking calls (the board kept alive meanwhile); 0 or -1 */
int net_scan(char *out, int cap);   /* "ssid,rssi,enc,ch\n" lines */
int net_join(const char *ssid, const char *pass);
int net_quit(void);
int net_resolve(const char *host, char ip[16]);

/* sockets 0..3: open returns the id or -1 */
enum { NET_TCP, NET_TLS, NET_UDP };
int net_open(int type, const char *host, int port);
int net_send(int id, const void *buf, int n);      /* bytes sent, or -1 */
int net_recv(int id, void *buf, int n);            /* bytes now, 0 none yet, -1 closed and empty */
int net_avail(int id);                              /* bytes waiting, 0 none yet, -1 closed and empty */
int net_close(int id);
const char *net_error(void);                        /* the module's last ERROR:reason */
void net_prog_end(void);    /* a program ended: the sockets it opened are closed */
