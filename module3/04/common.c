#include <errno.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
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

static int sem_change(int semid, int op)
{
    struct sembuf sb = { 0, (short)op, SEM_UNDO };

    while (semop(semid, &sb, 1) < 0)
        if (errno != EINTR)
            return -1;
    return 0;
}

int sem_lock(int semid)
{
    return sem_change(semid, -1);
}

int sem_unlock(int semid)
{
    return sem_change(semid, 1);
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