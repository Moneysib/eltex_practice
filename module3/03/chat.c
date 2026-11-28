#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <mqueue.h>
#include <sys/wait.h>
#include "chat.h"

static volatile sig_atomic_t peer_done = 0;

static void on_usr1(int sig)
{
    (void)sig;
    stop = 1;
    peer_done = 1;
}

/* Создает/открывает обе очереди. Возвращает 1 (создатель), 0 (подключился), -1 (ошибка) */
static int open_queues(const char *n1, const char *n2, mqd_t *in, mqd_t *out)
{
    struct mq_attr attr;
    mqd_t q1, q2;
    int creator = 1;

    memset(&attr, 0, sizeof attr);
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = TEXT_LEN;

    /* вторую создаем первой: если _1 уже есть, то _2 гарантированно есть */
    q2 = mq_open(n2, O_CREAT | O_RDWR, 0600, &attr);
    q1 = mq_open(n1, O_CREAT | O_EXCL | O_RDWR, 0600, &attr);
    if (q1 == (mqd_t)-1 && errno == EEXIST)
    {
        creator = 0;
        q1 = mq_open(n1, O_RDWR);
    }
    if (q1 == (mqd_t)-1 || q2 == (mqd_t)-1)
    {
        perror("mq_open");
        return -1;
    }
    *in  = creator ? q1 : q2;
    *out = creator ? q2 : q1;
    return creator;
}

/* Дочерний процесс: только принимает сообщения */
static void receiver(mqd_t in)
{
    char buf[TEXT_LEN];
    unsigned prio;

    signal(SIGINT, SIG_DFL);
    while (mq_receive(in, buf, TEXT_LEN, &prio) >= 0)
    {
        buf[TEXT_LEN - 1] = '\0';
        if (prio == PRIO_END)
        {
            printf("Собеседник завершил чат\n");
            break;
        }
        printf("Собеседник: %s", buf);
    }
    kill(getppid(), SIGUSR1);
    _exit(0);
}

int run_chat(const char *name)
{
    char n1[NAME_LEN + 4], n2[NAME_LEN + 4], line[TEXT_LEN];
    mqd_t in, out;
    struct timespec ts;

    snprintf(n1, sizeof n1, "/%s_1", name);
    snprintf(n2, sizeof n2, "/%s_2", name);

    int creator = open_queues(n1, n2, &in, &out);
    if (creator < 0)
        return 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_usr1;
    sigaction(SIGUSR1, &sa, NULL);

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
        return 1;
    }
    if (pid == 0)
        receiver(in);

    printf("Чат %s: %s. Ctrl-C или Ctrl-D для выхода\n", name,
           creator ? "создатель" : "подключился");

    while (!stop && fgets(line, TEXT_LEN, stdin))
        if (mq_send(out, line, strlen(line) + 1, PRIO_MSG) < 0 && errno != EINTR)
        {
            perror("mq_send");
            break;
        }

    if (!peer_done)
    {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        mq_timedsend(out, "end", 4, PRIO_END, &ts);
    }
    if (stop && !peer_done)
        printf("Завершение по сигналу\n");

    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    mq_close(in);
    mq_close(out);
    if (creator)
    {
        mq_unlink(n1);
        mq_unlink(n2);
    }
    return 0;
}