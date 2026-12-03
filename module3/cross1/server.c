#include <unistd.h>
#include "raw.h"

#define BUCKETS 256

struct node
{
    struct in_addr ip;
    uint16_t port;
    unsigned count;
    struct node *next;
};

static struct node *table[BUCKETS];

static struct node **find(struct in_addr ip, uint16_t port)
{
    struct node **pp = &table[(((uint32_t)ip.s_addr ^ port) * 2654435761u) >> 24];
    while (*pp && ((*pp)->ip.s_addr != ip.s_addr || (*pp)->port != port))
        pp = &(*pp)->next;
    return pp;
}

static unsigned next_number(struct in_addr ip, uint16_t port)
{
    struct node **pp = find(ip, port);
    if (!*pp && (*pp = calloc(1, sizeof **pp)))
    {
        (*pp)->ip = ip;
        (*pp)->port = port;
    }
    return *pp ? ++(*pp)->count : 0;
}

static void forget(struct in_addr ip, uint16_t port)
{
    struct node **pp = find(ip, port), *n = *pp;
    if (n)
    {
        *pp = n->next;
        free(n);
    }
}

int main(int argc, char *argv[])
{
    int port = argc == 1 ? DEFAULT_PORT : argc == 2 ? parse_port(argv[1]) : -1;
    if (port < 0)
    {
        fprintf(stderr, "Использование:\n  %s [порт]\n(по умолчанию порт %d; нужны права root)\n",
                argv[0], DEFAULT_PORT);
        return 2;
    }
    setup_signals();

    int sock = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
    if (sock < 0)
    {
        perror("socket (нужны права root)");
        return 1;
    }
    printf("Эхо-сервер: UDP-порт %d. Ctrl-C для выхода\n", port);

    char buf[2048], reply[MAX_DATA + 16];
    while (!stop)
    {
        struct pkt p;
        int r = recv_udp(sock, buf, sizeof buf, &p);
        if (r < 0 && errno != EINTR && errno != ECONNREFUSED)
        {
            perror("recv");
            break;
        }
        if (r <= 0 || p.dport != port || p.len > MAX_DATA)
            continue;

        if (p.len == 0)
        {
            forget(p.src, p.sport);
            printf("%s:%u закрыл соединение\n", inet_ntoa(p.src), p.sport);
            continue;
        }
        unsigned num = next_number(p.src, p.sport);
        if (!num)
            continue;
        int n = snprintf(reply, sizeof reply, "%.*s %u", (int)p.len, p.data, num);
        printf("%s:%u: %.*s (№ %u)\n", inet_ntoa(p.src), p.sport, (int)p.len, p.data, num);
        send_udp(sock, p.src, port, p.sport, reply, n);
    }
    for (int i = 0; i < BUCKETS; i++)
        for (struct node *n = table[i], *next; n; n = next)
        {
            next = n->next;
            send_udp(sock, n->ip, port, n->port, "", 0);
            free(n);
        }
    close(sock);
    return 0;
}