CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_GNU_SOURCE

taxi: taxi.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f taxi

.PHONY: clean