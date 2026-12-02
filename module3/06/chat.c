#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "chat.h"

static int send_msg(int sock, const struct sockaddr_in *to, unsigned id,
                    char type, const char *name, const char *text)
{
    char buf[MSG_LEN];
    int len = snprintf(buf, sizeof buf, "%c %u %s %s", type, id, name, text);

    if (sendto(sock, buf, len, 0, (const struct sockaddr *)to, sizeof *to) < 0)
    {
        perror("sendto");
        return -1;
    }
    return 0;
}

static void show(const char *buf, unsigned id)
{
    char type, name[NAME_LEN];
    unsigned from;
    int n = 0;

    if (sscanf(buf, "%c %u %31s %n", &type, &from, name, &n) < 3 || from == id)
        return;
    if (type == MSG_JOIN)
        printf("*** %s появился в сети\n", name);
    else if (type == MSG_LEAVE)
        printf("*** %s вышел из сети\n", name);
    else if (type == MSG_TEXT)
        printf("%s: %s\n", name, buf + n);
}

int run_chat(const char *name, struct in_addr bcast, int port)
{
    int sock = socket(PF_INET, SOCK_DGRAM, 0);
    if (sock < 0)
    {
        perror("socket");
        return 1;
    }

    int on = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);

    struct sockaddr_in me, to;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    me.sin_port = htons(port);
    me.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&me, sizeof me) < 0)
    {
        perror("bind");
        close(sock);
        return 1;
    }
    to = me;
    to.sin_addr = bcast;

    unsigned id = (unsigned)time(NULL) ^ ((unsigned)getpid() << 16);
    if (send_msg(sock, &to, id, MSG_JOIN, name, "") < 0)
    {
        close(sock);
        return 1;
    }
    printf("Чат: %s, порт %d. Ctrl-C или Ctrl-D для выхода\n", name, port);

    struct pollfd fds[2] = { { 0, POLLIN, 0 }, { sock, POLLIN, 0 } };
    char line[TEXT_LEN], buf[MSG_LEN];

    while (!stop)
    {
        if (poll(fds, 2, -1) < 0)
        {
            if (errno == EINTR)
                continue;
            perror("poll");
            break;
        }
        if (fds[1].revents & POLLIN)
        {
            ssize_t n = recvfrom(sock, buf, sizeof buf - 1, 0, NULL, NULL);
            if (n > 0)
            {
                buf[n] = '\0';
                show(buf, id);
            }
        }
        if (fds[0].revents & (POLLIN | POLLHUP))
        {
            if (!fgets(line, sizeof line, stdin))
                break;
            line[strcspn(line, "\n")] = '\0';
            if (line[0])
                send_msg(sock, &to, id, MSG_TEXT, name, line);
        }
    }

    send_msg(sock, &to, id, MSG_LEAVE, name, "");
    if (stop)
        printf("Завершение по сигналу\n");
    close(sock);
    return 0;
}