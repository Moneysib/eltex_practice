#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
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

int main(int argc, char *argv[])
{
    char *end = NULL;
    long size = DEFAULT_SIZE;

    if (argc == 3)
        size = strtol(argv[2], &end, 10);
    if (argc < 2 || argc > 3 || !valid_name(argv[1]) ||
        (argc == 3 && (*end || size < MIN_SIZE || size > MAX_SIZE)))
    {
        fprintf(stderr, "Использование:\n  %s имя [размер_памяти]\n"
                        "(имя: до %d символов, без '/'; размер: от %d до %d байт, по умолчанию %d)\n",
                argv[0], NAME_LEN - 1, MIN_SIZE, MAX_SIZE, DEFAULT_SIZE);
        return 2;
    }

    char shm_name[NAME_BUF], sem_name[NAME_BUF];
    make_names(argv[1], shm_name, sem_name);

    int fd = shm_open(shm_name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0)
    {
        if (errno == EEXIST)
            fprintf(stderr, "Сегмент %s уже существует (другой производитель? см. /dev/shm)\n", shm_name);
        else
            perror("shm_open");
        return 1;
    }
    char *mem = MAP_FAILED;
    if (ftruncate(fd, size) == 0)
        mem = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mem == MAP_FAILED)
    {
        perror("ftruncate/mmap");
        shm_unlink(shm_name);
        return 1;
    }

    sem_t *sem = sem_open(sem_name, O_CREAT | O_EXCL | O_RDWR, 0600, 0);
    if (sem == SEM_FAILED)
    {
        perror("sem_open");
        shm_unlink(shm_name);
        return 1;
    }

    struct header *h = (struct header *)mem;
    h->size = (int)size;
    h->free_off = FIRST_OFF;
    h->last = 0;
    h->done = 0;
    sem_post(sem);

    install_signals();
    setvbuf(stdout, NULL, _IOLBF, 0);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    printf("Производитель %d: сегмент %s, %ld байт\n", getpid(), shm_name, size);

    while (!stop)
    {
        int off = 0, n = 0;
        mem_lock(sem);
        int ok = generate(mem, &off, &n);
        if (!ok)
            h->done = 1;
        mem_unlock(sem);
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
        mem_lock(sem);
        h->done = 1;
        mem_unlock(sem);
        printf("Производитель: завершение по сигналу\n");
    }

    while (!stop)
    {
        mem_lock(sem);
        int pending = first_pending(mem);
        mem_unlock(sem);
        if (!pending)
        {
            printf("Производитель: все наборы обработаны\n");
            break;
        }
        printf("Производитель: не все наборы обработаны, сплю\n");
        pause_ms(PAUSE_MS);
    }

    munmap(mem, (size_t)size);
    sem_close(sem);
    sem_unlink(sem_name);
    shm_unlink(shm_name);
    return 0;
}