CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_DEFAULT_SOURCE
OBJS   = main.o chat.o

chat: $(OBJS)
	$(CC) $(OBJS) -o $@

%.o: %.c chat.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o chat

.PHONY: clean