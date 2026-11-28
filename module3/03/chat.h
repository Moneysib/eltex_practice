#ifndef CHAT_H_
#define CHAT_H_

#include <signal.h>

#define TEXT_LEN 256
#define NAME_LEN 64
#define PRIO_MSG 1
#define PRIO_END 10

extern volatile sig_atomic_t stop;

int run_chat(const char *name);

#endif