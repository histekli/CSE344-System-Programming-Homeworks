CC = gcc
CFLAGS = -Wall -Wextra -pthread -g
LDFLAGS = -pthread

all: server client

server: server.c common.h
	$(CC) $(CFLAGS) server.c -o server $(LDFLAGS)

client: client.c common.h
	$(CC) $(CFLAGS) client.c -o client $(LDFLAGS)

clean:
	rm -f server client *.o

.PHONY: all clean 