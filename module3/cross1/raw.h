#ifndef RAW_H_
#define RAW_H_

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/udp.h>

#define DEFAULT_PORT 52000
#define TEXT_LEN     256
#define MAX_DATA     1024

struct pkt
{
    struct in_addr src;
    uint16_t sport, dport;
    const char *data;
    size_t len;
};

static inline int send_udp(int sock, struct in_addr to, uint16_t sport, uint16_t dport,
                           const void *data, size_t len)
{
    char buf[sizeof(struct udphdr) + MAX_DATA + 16];
    struct udphdr udp = { .source = htons(sport), .dest = htons(dport),
                          .len = htons(sizeof udp + len), .check = 0 };
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_addr = to };

    if (len > MAX_DATA + 16)
        return -1;
    memcpy(buf, &udp, sizeof udp);
    memcpy(buf + sizeof udp, data, len);
    if (sendto(sock, buf, sizeof udp + len, 0, (struct sockaddr *)&addr, sizeof addr) < 0)
    {
        perror("sendto");
        return -1;
    }
    return 0;
}

static inline int recv_udp(int sock, char *buf, size_t size, struct pkt *p)
{
    struct sockaddr_in from;
    socklen_t fromlen = sizeof from;
    struct iphdr ip;
    struct udphdr udp;

    ssize_t n = recvfrom(sock, buf, size, 0, (struct sockaddr *)&from, &fromlen);
    if (n < 0)
        return -1;
    if (n < (ssize_t)sizeof ip)
        return 0;
    memcpy(&ip, buf, sizeof ip);
    size_t off = ip.ihl * 4;
    if (ip.protocol != IPPROTO_UDP || off < sizeof ip || off + sizeof udp > (size_t)n)
        return 0;
    memcpy(&udp, buf + off, sizeof udp);
    size_t len = ntohs(udp.len);
    if (len < sizeof udp || off + len > (size_t)n)
        return 0;

    p->src = from.sin_addr;
    p->sport = ntohs(udp.source);
    p->dport = ntohs(udp.dest);
    p->data = buf + off + sizeof udp;
    p->len = len - sizeof udp;
    return 1;
}

static inline int parse_port(const char *s)
{
    char *end;
    long p = strtol(s, &end, 10);
    return *s && !*end && p >= 1024 && p <= 65535 ? (int)p : -1;
}

static volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static inline void setup_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    setvbuf(stdout, NULL, _IOLBF, 0);
}

#endif