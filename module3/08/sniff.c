#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/ethernet.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <linux/if_packet.h>

#define CHAT_PORT 51000
#define MAX_PKTS  10000
#define PREVIEW   128

struct filter
{
    const char *name;
    int port;
    int chat;
};

static const struct filter filters[] = {
    { "chat", CHAT_PORT, 1 },
    { "dns",  53,        0 },
    { "all",  0,         0 },
};

struct rec
{
    double t;
    uint8_t smac[6], dmac[6];
    struct in_addr src, dst;
    uint16_t sport, dport;
    size_t len, stored;
    uint8_t data[PREVIEW];
};

static struct rec recs[MAX_PKTS];
static volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static int is_chat(const uint8_t *p, size_t n)
{
    return n >= 4 && strchr("JML", p[0]) && p[1] == ' ' && p[2] >= '0' && p[2] <= '9';
}

static int get_filter(const char *s, struct filter *f)
{
    for (size_t i = 0; i < sizeof filters / sizeof *filters; i++)
        if (strcmp(s, filters[i].name) == 0)
            return *f = filters[i], 1;
    char *end;
    long port = strtol(s, &end, 10);
    if (!*s || *end || port < 1 || port > 65535)
        return 0;
    *f = (struct filter){ s, (int)port, 0 };
    return 1;
}

static int parse(const uint8_t *f, size_t n, const struct filter *flt, struct rec *r)
{
    struct ether_header eth;
    struct iphdr ip;
    struct udphdr udp;

    if (n < sizeof eth + sizeof ip + sizeof udp)
        return 0;
    memcpy(&eth, f, sizeof eth);
    memcpy(&ip, f + sizeof eth, sizeof ip);
    size_t ihl = ip.ihl * 4, off = sizeof eth + ihl;
    if (ntohs(eth.ether_type) != ETHERTYPE_IP || ip.version != 4 || ip.protocol != IPPROTO_UDP ||
        ihl < sizeof ip || (ntohs(ip.frag_off) & IP_OFFMASK) || off + sizeof udp > n)
        return 0;
    memcpy(&udp, f + off, sizeof udp);

    int sport = ntohs(udp.source), dport = ntohs(udp.dest);
    size_t len = ntohs(udp.len) - sizeof udp, have = n - off - sizeof udp;
    if (ntohs(udp.len) < sizeof udp)
        return 0;
    if (len > have)
        len = have;
    const uint8_t *data = f + off + sizeof udp;
    if ((flt->port && sport != flt->port && dport != flt->port) ||
        (flt->chat && !is_chat(data, len)))
        return 0;

    memcpy(r->smac, eth.ether_shost, 6);
    memcpy(r->dmac, eth.ether_dhost, 6);
    r->src.s_addr = ip.saddr;
    r->dst.s_addr = ip.daddr;
    r->sport = sport;
    r->dport = dport;
    r->len = len;
    r->stored = len < PREVIEW ? len : PREVIEW;
    memcpy(r->data, data, r->stored);
    return 1;
}

static void dns_name(const uint8_t *p, size_t n, char *out, size_t size)
{
    size_t i = 12, o = 0;
    while (i < n && p[i] && i + 1 + p[i] <= n && o + p[i] + 2 < size)
    {
        if (o)
            out[o++] = '.';
        memcpy(out + o, p + i + 1, p[i]);
        o += p[i];
        i += p[i] + 1;
    }
    out[o] = '\0';
}

static void print_mac(FILE *out, const uint8_t *m)
{
    fprintf(out, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static void print_all(FILE *out, int n, const struct filter *flt, const char *ifname,
                      const struct timespec *start)
{
    char tm[32];
    time_t sec = start->tv_sec;
    strftime(tm, sizeof tm, "%Y-%m-%d %H:%M:%S", localtime(&sec));
    fprintf(out, "Фильтр: %s (UDP, %s", flt->name, flt->port ? "порт " : "любой порт");
    if (flt->port)
        fprintf(out, "%d", flt->port);
    fprintf(out, "), интерфейс: %s\n", ifname ? ifname : "любой");
    fprintf(out, "Начало захвата: %s.%06ld\nЗахвачено пакетов: %d\n", tm, start->tv_nsec / 1000, n);

    for (int i = 0; i < n; i++)
    {
        const struct rec *r = &recs[i];
        fprintf(out, "\n#%d  время %.6f с\n  MAC: ", i + 1, r->t);
        print_mac(out, r->smac);
        fputs(" -> ", out);
        print_mac(out, r->dmac);
        fprintf(out, "\n  IP:  %s", inet_ntoa(r->src));
        fprintf(out, " -> %s\n  UDP: %u -> %u, данных %zu байт\n  ", inet_ntoa(r->dst),
                r->sport, r->dport, r->len);

        if ((r->sport == 53 || r->dport == 53) && r->stored >= 12)
        {
            char name[128];
            dns_name(r->data, r->stored, name, sizeof name);
            fprintf(out, "DNS %s, id=0x%04x, имя: %s\n", r->data[2] & 0x80 ? "ответ" : "запрос",
                    r->data[0] << 8 | r->data[1], name);
            continue;
        }
        fputs("Данные: ", out);
        for (size_t k = 0; k < r->stored; k++)
            fputc(r->data[k] < 32 || r->data[k] == 127 ? '.' : r->data[k], out);
        fputs(r->stored < r->len ? "...\n" : "\n", out);
    }
}

int main(int argc, char *argv[])
{
    struct filter flt;
    const char *ifname = argc > 2 && strcmp(argv[2], "any") ? argv[2] : NULL;
    unsigned ifindex = ifname ? if_nametoindex(ifname) : 0;

    if (argc < 2 || argc > 4 || !get_filter(argv[1], &flt) || (ifname && !ifindex))
    {
        fprintf(stderr, "Использование:\n  %s фильтр [интерфейс [файл]]\n"
                        "Фильтры: chat (сообщения чата из задания 6, порт %d), dns (порт 53),\n"
                        "         all (любой UDP) или номер порта.\n"
                        "Интерфейс: имя (например lo, eth0) или any. Остановка захвата: Ctrl-C.\n"
                        "Нужны права root.\n", argv[0], CHAT_PORT);
        return 2;
    }
    FILE *file = argc == 4 ? fopen(argv[3], "w") : NULL;
    if (argc == 4 && !file)
    {
        perror(argv[3]);
        return 1;
    }

    int sock = socket(AF_PACKET, SOCK_RAW, htons(ETHERTYPE_IP));
    if (sock < 0)
    {
        perror("socket (нужны права root)");
        return 1;
    }
    struct sockaddr_ll sll = { .sll_family = AF_PACKET, .sll_protocol = htons(ETHERTYPE_IP),
                               .sll_ifindex = ifindex };
    struct timeval tv = { 1, 0 };   /* recv раз в секунду возвращает управление - проверка stop */
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    if (bind(sock, (struct sockaddr *)&sll, sizeof sll) < 0)
    {
        perror("bind");
        return 1;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    struct timespec start, now;
    uint8_t buf[65536];
    int n = 0;
    clock_gettime(CLOCK_REALTIME, &start);
    fprintf(stderr, "Захват начат (Ctrl-C - остановить)\n");

    while (!stop && n < MAX_PKTS)
    {
        ssize_t len = recv(sock, buf, sizeof buf, 0);
        if (len < 0)
        {
            if (errno == EINTR || errno == EAGAIN)
                continue;
            perror("recv");
            break;
        }
        clock_gettime(CLOCK_REALTIME, &now);
        if (parse(buf, len, &flt, &recs[n]))
        {
            recs[n].t = (now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9;
            n++;
        }
    }
    close(sock);

    print_all(stdout, n, &flt, ifname, &start);
    if (file)
    {
        print_all(file, n, &flt, ifname, &start);
        fclose(file);
    }
    return 0;
}