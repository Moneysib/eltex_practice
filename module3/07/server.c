#include <errno.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include "proto.h"

#define MAX_CLIENTS 128
#define OUT_MAX     (8 * MAX_PAYLOAD)

struct client
{
    int fd;
    char name[NAME_LEN];
    char *in, *out;
    size_t inlen, outlen;
};

static struct client cl[MAX_CLIENTS];
static int ep;

static void flush(struct client *c)
{
    while (c->outlen)
    {
        ssize_t n = send(c->fd, c->out, c->outlen, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
        {
            if (errno != EAGAIN)
                shutdown(c->fd, SHUT_RDWR);
            break;
        }
        c->outlen -= n;
        memmove(c->out, c->out + n, c->outlen);
    }
    struct epoll_event ev = { .events = c->outlen ? EPOLLIN | EPOLLOUT : EPOLLIN, .data.ptr = c };
    epoll_ctl(ep, EPOLL_CTL_MOD, c->fd, &ev);
}

static void queue(struct client *c, const void *data, size_t len)
{
    char *p = c->outlen + len <= OUT_MAX ? realloc(c->out, c->outlen + len) : NULL;
    if (!p)
    {
        shutdown(c->fd, SHUT_RDWR);
        return;
    }
    c->out = p;
    memcpy(c->out + c->outlen, data, len);
    c->outlen += len;
    flush(c);
}

static void broadcast(const struct client *from, const void *frame, size_t len)
{
    for (struct client *c = cl; c < cl + MAX_CLIENTS; c++)
        if (c->in && c->name[0] && c != from)
            queue(c, frame, len);
}

static void drop(struct client *c)
{
    char name[NAME_LEN];
    snprintf(name, sizeof name, "%s", c->name);
    epoll_ctl(ep, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    free(c->in);
    free(c->out);
    memset(c, 0, sizeof *c);
    if (name[0])
    {
        struct hdr h;
        printf("- %s\n", name);
        fill_hdr(&h, MSG_LEAVE, name, 0);
        broadcast(NULL, &h, sizeof h);
    }
}

static int on_frame(struct client *c, struct hdr *h, size_t size)
{
    h->name[NAME_LEN - 1] = '\0';
    if (!c->name[0])
    {
        if (h->type != MSG_JOIN || !valid_name(h->name))
            return -1;
        memcpy(c->name, h->name, NAME_LEN);
        printf("+ %s\n", c->name);
    }
    else if (h->type != MSG_TEXT && h->type != MSG_FILE)
        return -1;
    memcpy(h->name, c->name, NAME_LEN);
    broadcast(c, h, size);
    return 0;
}

static void on_read(struct client *c)
{
    ssize_t n = recv(c->fd, c->in + c->inlen, FRAME_MAX - c->inlen, 0);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR))
    {
        drop(c);
        return;
    }
    if (n > 0)
        c->inlen += n;

    size_t sz;
    while ((sz = frame_size(c->in, c->inlen)) != 0)
    {
        if (sz == BAD || on_frame(c, (struct hdr *)c->in, sz) < 0)
        {
            drop(c);
            return;
        }
        memmove(c->in, c->in + sz, c->inlen -= sz);
    }
}

static void on_accept(int ls)
{
    int fd = accept4(ls, NULL, NULL, SOCK_NONBLOCK);
    if (fd < 0)
        return;
    struct client *c = cl;
    while (c < cl + MAX_CLIENTS && c->in)
        c++;
    if (c == cl + MAX_CLIENTS || !(c->in = malloc(FRAME_MAX)))
    {
        close(fd);
        return;
    }
    c->fd = fd;
    struct epoll_event ev = { .events = EPOLLIN, .data.ptr = c };
    epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev);
}

int main(int argc, char *argv[])
{
    int port = argc == 1 ? DEFAULT_PORT : argc == 2 ? parse_port(argv[1]) : -1;
    if (port < 0)
    {
        fprintf(stderr, "Использование:\n  %s [порт]\n(по умолчанию порт %d)\n", argv[0], DEFAULT_PORT);
        return 2;
    }
    setup_signals();

    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0)
    {
        perror("socket");
        return 1;
    }
    int on = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);

    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(port) };
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(ls, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(ls, 5) < 0)
    {
        perror("bind/listen");
        close(ls);
        return 1;
    }

    ep = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLIN, .data.ptr = NULL };
    epoll_ctl(ep, EPOLL_CTL_ADD, ls, &ev);
    printf("Сервер: порт %d. Ctrl-C для выхода\n", port);

    struct epoll_event evs[16];
    while (!stop)
    {
        int n = epoll_wait(ep, evs, 16, -1);
        if (n < 0 && errno != EINTR)
        {
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++)
        {
            struct client *c = evs[i].data.ptr;
            if (!c)
                on_accept(ls);
            else
            {
                if (evs[i].events & EPOLLOUT)
                    flush(c);
                if (evs[i].events & (EPOLLIN | EPOLLHUP | EPOLLERR))
                    on_read(c);
            }
        }
    }
    close(ls);
    return 0;
}