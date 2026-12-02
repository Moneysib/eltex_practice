#ifndef PROTO_H_
#define PROTO_H_

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>

#define NAME_LEN     32
#define TEXT_LEN     256
#define MAX_PAYLOAD  (1 << 20)
#define DEFAULT_PORT 51000
#define BAD          ((size_t)-1)

#define MSG_JOIN  'J'
#define MSG_TEXT  'M'
#define MSG_FILE  'F'
#define MSG_LEAVE 'L'

struct hdr
{
    uint32_t len;
    char type;
    char name[NAME_LEN];
} __attribute__((packed));

#define FRAME_MAX (sizeof(struct hdr) + MAX_PAYLOAD)

static inline void fill_hdr(struct hdr *h, char type, const char *name, size_t len)
{
    memset(h, 0, sizeof *h);
    h->len = htonl(len);
    h->type = type;
    snprintf(h->name, NAME_LEN, "%s", name);
}

static inline size_t frame_size(const char *buf, size_t n)
{
    if (n < sizeof(struct hdr))
        return 0;
    size_t len = ntohl(((const struct hdr *)buf)->len);
    if (len > MAX_PAYLOAD)
        return BAD;
    return n >= sizeof(struct hdr) + len ? sizeof(struct hdr) + len : 0;
}

static inline int valid_name(const char *t)
{
    return t[0] && strlen(t) < NAME_LEN && !strpbrk(t, " \t\r\n/");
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