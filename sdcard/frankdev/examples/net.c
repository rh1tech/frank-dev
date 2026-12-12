/* net.c: the network from C: the link, a name looked up, a page fetched with
 * fk_http_get, and the same request by hand on a TCP socket. */
#include <fk.h>
#include <stdio.h>
#include <string.h>

static char page[16384];

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "example.com";
    fk_net_t n;
    if (!fk_net_status(&n)) {
        printf("not online (%s): join a network first (F9, Network, or: net join SSID PASSWORD)\n",
               n.ready ? "the module is up" : "no module");
        return 1;
    }
    printf("online: %s, %s, %d dBm\n", n.ssid, n.ip, n.rssi);
    char ip[16];
    if (fk_dns(host, ip) == 0) printf("%s is %s\n", host, ip);

    char url[160];
    snprintf(url, sizeof url, "http://%s/", host);
    int status;
    const int len = fk_http_get(url, page, sizeof page, &status);
    if (len < 0) printf("fk_http_get: %s\n", fk_net_error());
    else printf("fk_http_get %s: HTTP %d, %d bytes\n", url, status, len);

    /* by hand: a socket, a request, the reply as it comes */
    const int s = fk_sock_open(FK_TCP, host, 80);
    if (s < 0) {
        printf("fk_sock_open: %s\n", fk_net_error());
        return 1;
    }
    char req[200];
    const int rn = snprintf(req, sizeof req, "HEAD / HTTP/1.0\r\nHost: %s\r\n\r\n", host);
    fk_sock_send(s, req, rn);
    int got = 0, k;
    unsigned long long t0 = fk_time_us();
    while ((k = fk_sock_recv(s, page + got, (int)sizeof page - 1 - got)) >= 0 && fk_time_us() - t0 < 10000000) got += k;
    page[got] = 0;
    fk_sock_close(s);
    char *eol = strchr(page, '\r');
    if (eol) *eol = 0;
    printf("by hand: %d bytes, the first line \"%s\"\n", got, page);
    return 0;
}
