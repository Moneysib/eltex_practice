CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_GNU_SOURCE

sniff: sniff.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f sniff

.PHONY: clean