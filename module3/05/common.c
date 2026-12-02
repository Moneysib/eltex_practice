#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include "common.h"

volatile sig_atomic_t stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

void install_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

void pause_ms(int ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

int valid_name(const char *name)
{
    return name[0] && strlen(name) < NAME_LEN && !strchr(name, '/');
}

void make_names(const char *name, char *shm_name, char *sem_name)
{
    snprintf(shm_name, NAME_BUF, "/%s", name);
    snprintf(sem_name, NAME_BUF, "/%s_sem", name);
}

int mem_lock(sem_t *sem)
{
    while (sem_wait(sem) < 0)
        if (errno != EINTR)
            return -1;
    return 0;
}

int mem_unlock(sem_t *sem)
{
    return sem_post(sem);
}

int first_pending(const char *mem)
{
    const struct header *h = (const struct header *)mem;

    if (!h->last)
        return 0;
    for (int off = FIRST_OFF; off;
         off = ((const struct block *)(mem + off))->next)
        if (((const struct block *)(mem + off))->count > 0)
            return off;
    return 0;
}