CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_XOPEN_SOURCE=700
TARGET = chat
OBJS   = main.o chat.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $^ -o $@ -lrt

%.o: %.c chat.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean