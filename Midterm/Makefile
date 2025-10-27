CC = gcc
CFLAGS = -Wall -pthread
TARGETS = bank_server client

SRC = $(wildcard *.c)

all: $(TARGETS)

bank_server: bank_server.c
	$(CC) $(CFLAGS) -o bank_server bank_server.c

client: client.c
	$(CC) $(CFLAGS) -o client client.c


clean:
	rm -f $(TARGETS) *.o AdaBank.bankLog
