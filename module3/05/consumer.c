#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "common.h"

int main(int argc, char *argv[])
{
    if (argc != 2 || !valid_name(argv[1]))
    {
        fprintf(stderr, "Использование:\n  %s имя\n(имя: до %d символов, без '/')\n",
                argv[0], NAME_LEN - 1);
        return 2;
    }

    char shm_name[NAME_BUF], sem_name[NAME_BUF];
    make_names(argv[1], shm_name, sem_name);

    sem_t *sem = sem_open(sem_name, 0);
    if (sem == SEM_FAILED)
    {
        fprintf(stderr, "Производитель не запущен (нет семафора %s)\n", sem_name);
        return 1;
    }
    int fd = shm_open(shm_name, O_RDWR, 0);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) < 0)
    {
        perror("shm_open/fstat");
        return 1;
    }
    char *mem = mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mem == MAP_FAILED)
    {
        perror("mmap");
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

        if (mem_lock(sem) < 0)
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
        mem_unlock(sem);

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

    munmap(mem, (size_t)st.st_size);
    sem_close(sem);
    printf("Потребитель %d: завершил работу, обработано наборов: %d\n", getpid(), processed);
    return 0;
}