#ifndef COMMON_H_
#define COMMON_H_

#include <signal.h>
#include <semaphore.h>

#define NAME_LEN    64
#define NAME_BUF    (NAME_LEN + 8)
#define DEFAULT_SIZE 1024
#define MIN_SIZE    64
#define MAX_SIZE    (1 << 20)
#define MAX_NUMS    10
#define MAX_VALUE   1000
#define PAUSE_MS    200
#define IDLE_MS     20

struct header
{
    int size;
    int free_off;
    int last;
    int done;
};

struct block
{
    int count;
    int next;
    int data[];
};

#define FIRST_OFF ((int)sizeof(struct header))

extern volatile sig_atomic_t stop;

void install_signals(void);
void pause_ms(int ms);
int valid_name(const char *name);
void make_names(const char *name, char *shm_name, char *sem_name);
int mem_lock(sem_t *sem);
int mem_unlock(sem_t *sem);
int first_pending(const char *mem);

#endif