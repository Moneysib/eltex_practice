#include <stdio.h>
#include <string.h>
#include <signal.h>
#include "chat.h"

volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static int valid_name(const char *t)
{
    return t[0] && strlen(t) < NAME_LEN && !strchr(t, '/');
}

int main(int argc, char *argv[])
{
    if (argc != 2 || !valid_name(argv[1]))
    {
        fprintf(stderr, "Использование:\n  %s имя_очереди\n"
                        "(имя: до %d символов, без '/')\n", argv[0], NAME_LEN - 1);
        return 2;
    }

    /* без SA_RESTART: fgets/mq_send/mq_receive прерываются сигналом */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    setvbuf(stdout, NULL, _IOLBF, 0);

    return run_chat(argv[1]);
}