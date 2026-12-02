#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include "common.h"

static int generate(char *mem, int *off, int *n)
{
    struct header *h = (struct header *)mem;
    int room = (h->size - h->free_off - (int)sizeof(struct block)) / (int)sizeof(int);

    if (room < 1)
        return 0;
    *n = 1 + rand() % MAX_NUMS;
    if (*n > room)
        *n = room;
    *off = h->free_off;

    struct block *b = (struct block *)(mem + *off);
    b->count = *n;
    b->next = 0;
    for (int i = 0; i < *n; i++)
        b->data[i] = rand() % (2 * MAX_VALUE + 1) - MAX_VALUE;

    if (h->last)
        ((struct block *)(mem + h->last))->next = *off;
    h->last = *off;
    h->free_off += (int)sizeof(struct block) + *n * (int)sizeof(int);
    return 1;
}

static void cleanup(int shmid, int semid)
{
    if (shmid >= 0)
        shmctl(shmid, IPC_RMID, NULL);
    if (semid >= 0)
        semctl(semid, 0, IPC_RMID);
}

int main(int argc, char *argv[])
{
    char *end = NULL;
    long size = DEFAULT_SIZE;

    if (argc < 2 || argc > 3 ||
        (argc == 3 && (size = strtol(argv[2], &end, 10), *end || size < MIN_SIZE || size > MAX_SIZE)))
    {
        fprintf(stderr, "Использование:\n  %s файл_для_ftok [размер_памяти]\n"
                        "(размер: от %d до %d байт, по умолчанию %d)\n",
                argv[0], MIN_SIZE, MAX_SIZE, DEFAULT_SIZE);
        return 2;
    }

    key_t key = ftok(argv[1], PROJ_ID);
    if (key == (key_t)-1)
    {
        perror("ftok");
        return 1;
    }

    int shmid = shmget(key, (size_t)size, IPC_CREAT | IPC_EXCL | 0600);
    if (shmid < 0)
    {
        if (errno == EEXIST)
            fprintf(stderr, "Сегмент уже существует (другой производитель? см. ipcs, ipcrm)\n");
        else
            perror("shmget");
        return 1;
    }
    int semid = semget(key, 1, IPC_CREAT | IPC_EXCL | 0600);
    if (semid < 0)
    {
        perror("semget");
        cleanup(shmid, -1);
        return 1;
    }
    char *mem = shmat(shmid, NULL, 0);
    if (mem == (char *)-1)
    {
        perror("shmat");
        cleanup(shmid, semid);
        return 1;
    }

    struct header *h = (struct header *)mem;
    h->size = (int)size;
    h->free_off = FIRST_OFF;
    h->last = 0;
    h->done = 0;

    union semun arg;
    arg.val = 1;
    semctl(semid, 0, SETVAL, arg);

    install_signals();
    setvbuf(stdout, NULL, _IOLBF, 0);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    printf("Производитель %d: сегмент %ld байт, ключ 0x%x\n", getpid(), size, (unsigned)key);

    while (!stop)
    {
        int off = 0, n = 0;
        sem_lock(semid);
        int ok = generate(mem, &off, &n);
        if (!ok)
            h->done = 1;
        sem_unlock(semid);
        if (!ok)
        {
            printf("Производитель: память исчерпана, генерация завершена\n");
            break;
        }
        printf("Производитель: смещение %d, чисел %d:", off, n);
        for (int i = 0; i < n; i++)
            printf(" %d", ((struct block *)(mem + off))->data[i]);
        printf("\n");
        pause_ms(PAUSE_MS);
    }
    if (stop)
    {
        sem_lock(semid);
        h->done = 1;
        sem_unlock(semid);
        printf("Производитель: завершение по сигналу\n");
    }

    while (!stop)
    {
        sem_lock(semid);
        int pending = first_pending(mem);
        sem_unlock(semid);
        if (!pending)
        {
            printf("Производитель: все наборы обработаны\n");
            break;
        }
        printf("Производитель: не все наборы обработаны, сплю\n");
        pause_ms(PAUSE_MS);
    }

    struct shmid_ds ds;
    while (!stop && shmctl(shmid, IPC_STAT, &ds) == 0 && ds.shm_nattch > 1)
        pause_ms(PAUSE_MS);

    shmdt(mem);
    cleanup(shmid, semid);
    return 0;
}