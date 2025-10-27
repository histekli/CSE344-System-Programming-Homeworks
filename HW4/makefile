CC = gcc
CFLAGS = -Wall -Wextra -g -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200112L
LDFLAGS = -lpthread

all: LogAnalyzer

LogAnalyzer: 210104004058_main.o buffer.o
	$(CC) $(CFLAGS) -o LogAnalyzer 210104004058_main.o buffer.o $(LDFLAGS)

210104004058_main.o: 210104004058_main.c buffer.h
	$(CC) $(CFLAGS) -c 210104004058_main.c

buffer.o: buffer.c buffer.h
	$(CC) $(CFLAGS) -c buffer.c

clean:
	rm -f *.o LogAnalyzer