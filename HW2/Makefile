CC = gcc
TARGET = main

all: $(TARGET)

$(TARGET): main.c
	$(CC) main.c -o $(TARGET)

clean:
	rm -f $(TARGET) /tmp/fifo1 /tmp/fifo2 /tmp/daemon.log

log:
	cat /tmp/daemon.log