#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <arpa/inet.h>
#include "chat.h"

volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static int valid_name(const char *t)
{
    return t[0] && strlen(t) < NAME_LEN && !strpbrk(t, " \t\r\n");
}

int main(int argc, char *argv[])
{
    struct in_addr bcast;
    inet_aton("127.255.255.255", &bcast);
    long port = DEFAULT_PORT;
    char *end = NULL;

    if (argc >= 4)
        port = strtol(argv[3], &end, 10);
    if (argc < 2 || argc > 4 || !valid_name(argv[1]) ||
        (argc >= 3 && inet_aton(argv[2], &bcast) == 0) ||
        (argc == 4 && (*end || port < 1024 || port > 65535)))
    {
        fprintf(stderr, "Использование:\n  %s имя [адрес_рассылки [порт]]\n"
                        "(имя: до %d символов без пробелов; по умолчанию 255.255.255.255, порт %d)\n",
                argv[0], NAME_LEN - 1, DEFAULT_PORT);
        return 2;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stdin, NULL, _IONBF, 0);

    return run_chat(argv[1], bcast, (int)port);
}