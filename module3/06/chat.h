#ifndef CHAT_H_
#define CHAT_H_

#include <signal.h>
#include <netinet/in.h>

#define NAME_LEN     32
#define TEXT_LEN     256
#define MSG_LEN      512
#define DEFAULT_PORT 51000

#define MSG_JOIN  'J'
#define MSG_TEXT  'M'
#define MSG_LEAVE 'L'

extern volatile sig_atomic_t stop;

int run_chat(const char *name, struct in_addr bcast, int port);

#endif