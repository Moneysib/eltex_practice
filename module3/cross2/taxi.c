#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/timerfd.h>
#include <sys/wait.h>

#define MAX_DRIVERS 64

static volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

static void run_driver(int cmd_fd, int rep_fd)
{
    int tfd = timerfd_create(CLOCK_MONOTONIC, 0);
    int busy = 0;

    while (!stop && tfd >= 0)
    {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(cmd_fd, &set);
        FD_SET(tfd, &set);
        if (select((cmd_fd > tfd ? cmd_fd : tfd) + 1, &set, NULL, NULL, NULL) < 0)
        {
            if (errno == EINTR)
                continue;
            break;
        }
        if (FD_ISSET(tfd, &set))
        {
            uint64_t expired;
            if (read(tfd, &expired, sizeof expired) > 0)
                busy = 0;
            printf("[driver %d] задача выполнена, Available\n", getpid());
        }
        if (FD_ISSET(cmd_fd, &set))
        {
            char buf[64];
            int sec;
            ssize_t n = read(cmd_fd, buf, sizeof buf - 1);
            if (n <= 0)
                break;
            buf[n] = '\0';

            const char *ans = busy ? "Busy" : "Available";
            if (sscanf(buf, "task %d", &sec) == 1 && !busy)
            {
                struct itimerspec its = { .it_value = { .tv_sec = sec } };
                timerfd_settime(tfd, 0, &its, NULL);
                busy = 1;
                ans = "OK";
            }
            dprintf(rep_fd, "%s\n", ans);
        }
    }
    _exit(0);
}

struct driver
{
    pid_t pid;
    int to, from;
};

static struct driver drivers[MAX_DRIVERS];
static int ndrivers;

static void drop(int i)
{
    printf("driver %d завершён\n", drivers[i].pid);
    close(drivers[i].to);
    close(drivers[i].from);
    waitpid(drivers[i].pid, NULL, 0);
    memmove(&drivers[i], &drivers[i + 1], (--ndrivers - i) * sizeof *drivers);
}

static int ask(int i, const char *req, char *ans, size_t size)
{
    ssize_t n = write(drivers[i].to, req, strlen(req));
    if (n > 0)
        n = read(drivers[i].from, ans, size - 1);
    if (n < 0 && errno == EINTR)
        return -1;
    if (n <= 0)
    {
        drop(i);
        return -1;
    }
    ans[strcspn(ans, "\n")] = '\0';
    return 0;
}

static int find(int pid)
{
    for (int i = 0; i < ndrivers; i++)
        if (drivers[i].pid == pid)
            return i;
    printf("Нет driver с PID %d\n", pid);
    return -1;
}

static void create_driver(void)
{
    int cmd[2], rep[2];
    if (ndrivers == MAX_DRIVERS || pipe(cmd) < 0 || pipe(rep) < 0)
    {
        perror("create_driver");
        return;
    }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0)
    {
        close(cmd[1]);
        close(rep[0]);
        for (int i = 0; i < ndrivers; i++)
        {
            close(drivers[i].to);
            close(drivers[i].from);
        }
        run_driver(cmd[0], rep[1]);
    }
    close(cmd[0]);
    close(rep[1]);
    if (pid < 0)
    {
        perror("fork");
        close(cmd[1]);
        close(rep[0]);
        return;
    }
    drivers[ndrivers++] = (struct driver){ pid, cmd[1], rep[0] };
    printf("Создан driver, PID %d\n", pid);
}

int main(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, NULL, _IOLBF, 0);

    char line[128], cmd[32], ans[32];
    while (!stop)
    {
        if (isatty(0))
        {
            fputs("> ", stdout);
            fflush(stdout);
        }
        if (!fgets(line, sizeof line, stdin))
            break;
        int pid = 0, sec = 0;
        int n = sscanf(line, "%31s %d %d", cmd, &pid, &sec);
        int i;

        if (n < 1)
            continue;
        if (strcmp(cmd, "exit") == 0)
            break;
        else if (strcmp(cmd, "create_driver") == 0)
            create_driver();
        else if (strcmp(cmd, "get_drivers") == 0)
        {
            for (i = 0; i < ndrivers && !stop;)
                if (ask(i, "status\n", ans, sizeof ans) == 0)
                    printf("driver %d: %s\n", drivers[i++].pid, ans);
            if (!ndrivers)
                puts("Нет driver");
        }
        else if (strcmp(cmd, "get_status") == 0 && n >= 2)
        {
            if ((i = find(pid)) >= 0 && ask(i, "status\n", ans, sizeof ans) == 0)
                printf("driver %d: %s\n", pid, ans);
        }
        else if (strcmp(cmd, "send_task") == 0 && n >= 3 && sec > 0)
        {
            char req[32];
            snprintf(req, sizeof req, "task %d\n", sec);
            if ((i = find(pid)) >= 0 && ask(i, req, ans, sizeof ans) == 0)
            {
                if (strcmp(ans, "OK") == 0)
                    printf("Задача отправлена: driver %d занят на %d с\n", pid, sec);
                else
                    printf("Ошибка: driver %d: %s\n", pid, ans);
            }
        }
        else
            puts("Команды: create_driver | send_task pid task_timer | get_status pid | get_drivers | exit");
    }

    while (ndrivers)
        drop(0);
    return 0;
}