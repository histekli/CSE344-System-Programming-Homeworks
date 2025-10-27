# Final Project - Multi-threaded Distributed Chat and File Server

This project is a multi-threaded chat and file sharing server developed using POSIX libraries.

## Features

- Multi-client concurrent connection support
- Text-based chat functionality
- File sharing support
- Thread pool implementation
- Safe resource management

## How to Compile

To compile the project:

```bash
make
```

## How to Run

### Starting the Server

```bash
./server <port>
```

### Starting the Client

```bash
./client <server_ip> <port>
```

## Requirements

- GCC (GNU Compiler Collection)
- POSIX-compliant operating system (Linux)
- pthread library

## Technical Details

- POSIX threads (pthread) usage
- Socket programming
- Semaphore and mutex usage
- File I/O operations

## Description

This final project implements a multi-threaded distributed chat and file server that allows multiple clients to connect simultaneously, exchange messages, and share files. The server uses thread pools for efficient resource management and POSIX synchronization primitives for thread-safe operations. 