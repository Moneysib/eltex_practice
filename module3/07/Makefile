CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_GNU_SOURCE

all: server client

%: %.c proto.h
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f server client

.PHONY: all clean