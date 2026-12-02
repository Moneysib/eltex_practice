CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_XOPEN_SOURCE=700
TARGETS = producer consumer

all: $(TARGETS)

producer: producer.o common.o
	$(CC) $^ -o $@

consumer: consumer.o common.o
	$(CC) $^ -o $@

%.o: %.c common.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o $(TARGETS)

.PHONY: all clean