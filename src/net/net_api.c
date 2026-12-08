/*
 * frank-dev — the network for programs (<fk.h> fk_net_*, fk_wifi_*,
 * fk_sock_*, fk_http_get): net.c's calls, and an HTTP GET.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/prog.h"
#include "net.h"
#include "pico/stdlib.h"

typedef struct {
    int ready, online;
    char ssid[33], ip[16];
    int rssi;
} fk_net_t;

static int fk_net_status(fk_net_t *n) {
    net_status_t s;
    net_status(&s);
    if (n) {
        memset(n, 0, sizeof *n);
        n->ready = s.ready, n->online = s.wifi, n->rssi = s.rssi;
        snprintf(n->ssid, sizeof n->ssid, "%s", s.ssid);
        snprintf(n->ip, sizeof n->ip, "%s", s.ip);
    }
    return s.wifi;
}
static int fk_wifi_scan(char *out, int cap) { return net_scan(out, cap); }
static int fk_wifi_join(const char *ssid, const char *pass) { return net_join(ssid, pass ? pass : ""); }
static int fk_wifi_quit(void) { return net_quit(); }
static int fk_dns(const char *host, char *ip) { return net_resolve(host, ip); }
static int fk_sock_open(int type, const char *host, int port) { return net_open(type, host, port); }
static int fk_sock_send(int id, const void *buf, int n) { return net_send(id, buf, n); }
static int fk_sock_recv(int id, void *buf, int n) {
    prog_service();
    return net_recv(id, buf, n);
}
static int fk_sock_close(int id) { return net_close(id); }
static const char *fk_net_error(void) { return net_error(); }

/* http://host[:port]/path or https://...: (the agent says curl-compatible: sites
 * like wttr.in then answer in text for a terminal, not HTML) the body into buf (up to cap bytes;
 * the headers pass through it first), its length, the status in *status; -1
 * and fk_net_error() when it fails */
static int fk_http_get(const char *url, void *buf, int cap, int *status) {
    if (status) *status = 0;
    int tls = 0;
    if (!strncasecmp(url, "https://", 8)) tls = 1, url += 8;
    else if (!strncasecmp(url, "http://", 7)) url += 7;
    char host[128];
    int i = 0;
    while (url[i] && url[i] != '/' && url[i] != ':' && i < (int)sizeof host - 1) host[i] = url[i], i++;
    host[i] = 0;
    int port = tls ? 443 : 80;
    const char *p = url + i;
    if (*p == ':') port = atoi(p + 1), p = strchr(p, '/') ? strchr(p, '/') : "";
    const char *path = *p ? p : "/";
    if (!host[0] || cap < 64) return -1;
    const int id = net_open(tls ? NET_TLS : NET_TCP, host, port);
    if (id < 0) return -1;
    char req[400];
    const int rn = snprintf(req, sizeof req,
                            "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: frank-dev/" FW_VERSION " (curl-compatible)\r\n"
                            "Accept: text/plain, */*\r\nConnection: close\r\n\r\n", path, host);
    if (net_send(id, req, rn) != rn) {
        net_close(id);
        return -1;
    }
    char *b = buf;
    int n = 0;
    uint32_t last = time_us_32();
    for (;;) {
        const int k = net_recv(id, b + n, cap - 1 - n);
        if (k < 0) break;                       /* closed: the whole reply is in */
        if (k > 0) n += k, last = time_us_32();
        if (n >= cap - 1) break;                /* no room for more */
        if (time_us_32() - last > 15000000u) break;
        prog_service();
    }
    net_close(id);
    b[n] = 0;
    if (strncmp(b, "HTTP/", 5)) return -1;
    if (status) *status = atoi(strchr(b, ' ') ? strchr(b, ' ') + 1 : "0");
    char *body = strstr(b, "\r\n\r\n");
    if (!body) return 0;
    body += 4;
    const int len = n - (int)(body - b);
    memmove(b, body, (size_t)len);
    b[len] = 0;
    return len;
}

#define X(n, f) {n, (void *)(f)},
/* the clock from the internet in the settings' time zone: 0 or -1 */
static int fk_time_sync(void) { return net_time_sync(); }

const struct { const char *name; void *addr; } net_exports[] = {
    X("fk_net_status", fk_net_status) X("fk_wifi_scan", fk_wifi_scan) X("fk_wifi_join", fk_wifi_join)
    X("fk_wifi_quit", fk_wifi_quit) X("fk_dns", fk_dns) X("fk_sock_open", fk_sock_open)
    X("fk_sock_send", fk_sock_send) X("fk_sock_recv", fk_sock_recv) X("fk_sock_close", fk_sock_close)
    X("fk_net_error", fk_net_error) X("fk_http_get", fk_http_get) X("fk_time_sync", fk_time_sync)
};
#undef X
const unsigned net_exports_n = sizeof net_exports / sizeof net_exports[0];
