#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include "common.h"

int main(int argc, char *argv[])
{
    if (argc != 2)
    {
        fprintf(stderr, "Использование:\n  %s файл_для_ftok\n", argv[0]);
        return 2;
    }

    key_t key = ftok(argv[1], PROJ_ID);
    if (key == (key_t)-1)
    {
        perror("ftok");
        return 1;
    }
    int shmid = shmget(key, 0, 0);
    int semid = semget(key, 1, 0);
    if (shmid < 0 || semid < 0)
    {
        fprintf(stderr, "Производитель не запущен (нет сегмента/семафора)\n");
        return 1;
    }
    char *mem = shmat(shmid, NULL, 0);
    if (mem == (char *)-1)
    {
        perror("shmat");
        return 1;
    }

    install_signals();
    setvbuf(stdout, NULL, _IOLBF, 0);
    struct header *h = (struct header *)mem;
    int processed = 0;
    printf("Потребитель %d: подключился\n", getpid());

    while (!stop)
    {
        int off, n = 0, min = 0, max = 0, done;

        if (sem_lock(semid) < 0)
            break;
        off = first_pending(mem);
        done = h->done;
        if (off)
        {
            struct block *b = (struct block *)(mem + off);
            n = b->count;
            min = max = b->data[0];
            for (int i = 1; i < n; i++)
            {
                if (b->data[i] < min)
                    min = b->data[i];
                if (b->data[i] > max)
                    max = b->data[i];
            }
            b->count = 0;
        }
        sem_unlock(semid);

        if (off)
        {
            processed++;
            printf("Потребитель %d: смещение %d, чисел %d, min=%d, max=%d\n",
                   getpid(), off, n, min, max);
            pause_ms(PAUSE_MS);
        }
        else if (done)
            break;
        else
            pause_ms(IDLE_MS);
    }

    shmdt(mem);
    printf("Потребитель %d: завершил работу, обработано наборов: %d\n", getpid(), processed);
    return 0;
}