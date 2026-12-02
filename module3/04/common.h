#ifndef COMMON_H_
#define COMMON_H_

#include <signal.h>

#define PROJ_ID     'Q'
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

union semun
{
    int val;
    struct semid_ds *buf;
    unsigned short *array;
    struct seminfo *__buf;
};

extern volatile sig_atomic_t stop;

void install_signals(void);
void pause_ms(int ms);
int sem_lock(int semid);
int sem_unlock(int semid);
int first_pending(const char *mem);

#endif