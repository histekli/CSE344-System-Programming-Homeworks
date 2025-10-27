# Midterm Project - Bank Server with FIFO Communication

This project implements a bank server that communicates with clients using FIFO (Named Pipes).

## Files

- `bank_server.c` - Bank server implementation
- `client.c` - Client implementation
- `server_fifo.h` - Header file with common definitions
- `Makefile` - Build configuration
- `Client01.file`, `Client02.file`, `Client03.file` - Sample client data files
- `reportmidterm.pdf` - Detailed project report

## How to Compile

```bash
make
```

## How to Run

### Start the server:
```bash
./bank_server
```

### Run clients:
```bash
./client [client_id]
```

## Description

This midterm project demonstrates inter-process communication using FIFO (Named Pipes). The bank server handles multiple client requests concurrently, managing account operations like deposits, withdrawals, and balance inquiries.