#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <errno.h>
#include "server_fifo.h"

// Shared memory ve semaphore için isimler
#define SHM_NAME "/bank_shm"
#define SEM_NAME "/bank_sem"
#define MAX_ACCOUNTS 100

typedef struct
{
    char bank_id[32];
    char client_id[32];
    int balance;
    int is_active;
} Account;

typedef struct
{
    Account accounts[MAX_ACCOUNTS];
    int num_accounts;
} AccountDB;

typedef struct
{
    char *client_id; // Removed 'const' qualifier
    char *operation; // Removed 'const' qualifier
    int amount;
    char *client_fifo_name; // Removed 'const' qualifier
} TellerArgs;

// Function prototypes
pid_t Teller(void *(*func)(void *), void *arg_func);
int waitTeller(pid_t pid, int *status);
void *deposit(void *arg);
void *withdraw(void *arg);
void log_transaction(const char *bank_id, const char *operation, int amount, int balance);

// Global variables for shared memory and semaphore
AccountDB *shm_db = NULL;
sem_t *bank_sem = NULL;

// Shared memory bağlantısı
AccountDB *get_shared_db(int create)
{
    int fd;
    if (create)
        fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    else
        fd = shm_open(SHM_NAME, O_RDWR, 0666);

    if (fd == -1)
    {
        perror("shm_open");
        exit(1);
    }

    if (create)
    {
        if (ftruncate(fd, sizeof(AccountDB)) == -1)
        {
            perror("ftruncate");
            close(fd);
            exit(1);
        }
    }

    void *ptr = mmap(NULL, sizeof(AccountDB), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED)
    {
        perror("mmap");
        close(fd);
        exit(1);
    }
    close(fd);
    return (AccountDB *)ptr;
}

// POSIX semaphore bağlantısı
sem_t *get_bank_semaphore(int create)
{
    sem_t *sem;
    if (create)
        sem = sem_open(SEM_NAME, O_CREAT, 0666, 1);
    else
        sem = sem_open(SEM_NAME, 0);
    if (sem == SEM_FAILED)
    {
        perror("sem_open");
        exit(1);
    }
    return sem;
}

void generate_bank_id(char *buffer, int account_number)
{
    sprintf(buffer, "BankID_%02d", account_number + 1);
}

// Hesap bul (hem client_id hem de bank_id ile arama yapar)
Account *find_account(AccountDB *db, const char *id)
{
    for (int i = 0; i < db->num_accounts; ++i)
    {
        if (db->accounts[i].is_active &&
            (strcmp(db->accounts[i].client_id, id) == 0 || strcmp(db->accounts[i].bank_id, id) == 0))
        {
            return &db->accounts[i];
        }
    }
    return NULL;
}

// Hesap oluştur
Account *add_account(AccountDB *db, const char *client_id, int first_deposit)
{
    if (db->num_accounts >= MAX_ACCOUNTS)
        return NULL;
    Account *acc = &db->accounts[db->num_accounts];
    generate_bank_id(acc->bank_id, db->num_accounts);
    strncpy(acc->client_id, client_id, 31);
    acc->balance = first_deposit;
    acc->is_active = 1;
    db->num_accounts++;
    return acc;
}

// Teller process creation
pid_t Teller(void *(*func)(void *), void *arg_func)
{
    TellerArgs *args = (TellerArgs *)arg_func; // Cast argument
    pid_t pid = fork();
    if (pid == 0)
    {
        func(args);                   // Execute the function
        free(args->client_id);        // No warnings now
        free(args->operation);        // No warnings now
        free(args->client_fifo_name); // No warnings now
        free(args);                   // Free dynamically allocated memory
        exit(0);
    }
    return pid;
}

// Wait for Teller process
int waitTeller(pid_t pid, int *status)
{
    return waitpid(pid, status, 0);
}

// Deposit operation
void *deposit(void *arg)
{
    TellerArgs args = *(TellerArgs *)arg; // Copy arguments to avoid concurrency issues
    char buf[512];

    sem_wait(bank_sem); // ------ LOCK ------
    Account *acc = find_account(shm_db, args.client_id);

    if (!acc)
    {
        acc = add_account(shm_db, args.client_id, args.amount);
        if (!acc)
            snprintf(buf, sizeof(buf), "Server: Bank DB full, hesap acilamadi.");
        else
            snprintf(buf, sizeof(buf), "Hosgeldin %s! BankID: %s, Yatirdigin: %d, Bakiye: %d", args.client_id, acc->bank_id, args.amount, acc->balance);
    }
    else
    {
        acc->balance += args.amount;
        snprintf(buf, sizeof(buf), "%s, Hesabina %d kredi yatirildi. Bakiye: %d", acc->bank_id, args.amount, acc->balance);
    }

    sem_post(bank_sem); // ------ UNLOCK ------

    if (acc)
        log_transaction(acc->bank_id, "D", args.amount, acc->balance);

    printf("-- Teller PID%d is active serving %s (Deposit: %d)\n", getpid(), args.client_id, args.amount);

    // Open client FIFO and send response
    int client_fifo_fd = open(args.client_fifo_name, O_WRONLY);
    if (client_fifo_fd == -1)
    {
        perror("Server: Cannot open client FIFO");
        return NULL;
    }
    write(client_fifo_fd, buf, strlen(buf));
    close(client_fifo_fd);

    return NULL;
}

// Withdraw operation
void *withdraw(void *arg)
{
    TellerArgs args = *(TellerArgs *)arg; // Copy arguments to avoid concurrency issues
    char buf[512];

    sem_wait(bank_sem); // ------ LOCK ------
    Account *acc = find_account(shm_db, args.client_id);

    if (!acc)
    {
        snprintf(buf, sizeof(buf), "HATA: %s numaralı hesap bulunamadı!", args.client_id);
    }
    else if (acc->balance < args.amount)
    {
        snprintf(buf, sizeof(buf), "%s, Yetersiz bakiye! Kalan: %d", acc->bank_id, acc->balance);
    }
    else if (acc->balance == args.amount)
    {
        snprintf(buf, sizeof(buf), "%s, Son %d kredini de çektin. Hesap kapatıldı.", acc->bank_id, args.amount);
        acc->balance = 0;
        acc->is_active = 0; // Hesap kapatıldı
    }
    else
    {
        acc->balance -= args.amount;
        snprintf(buf, sizeof(buf), "%s, %d kredi çekildi. Yeni bakiye: %d", acc->bank_id, args.amount, acc->balance);
    }

    sem_post(bank_sem); // ------ UNLOCK ------

    if (acc)
        log_transaction(acc->bank_id, "W", args.amount, acc->balance);

    printf("-- Teller PID%d is active serving %s (Withdraw: %d)\n", getpid(), args.client_id, args.amount);

    // Open client FIFO and send response
    int client_fifo_fd = open(args.client_fifo_name, O_WRONLY);
    if (client_fifo_fd == -1)
    {
        perror("Server: Cannot open client FIFO");
        return NULL;
    }
    write(client_fifo_fd, buf, strlen(buf));
    close(client_fifo_fd);

    return NULL;
}

// Log transaction to file
void log_transaction(const char *bank_id, const char *operation, int amount, int balance)
{
    FILE *log_file = fopen("AdaBank.bankLog", "a");
    if (log_file)
    {
        fprintf(log_file, "%s %s %d %d\n", bank_id, operation, amount, balance);
        fclose(log_file);
    }
    printf("Client %s %s %d credits... updating log\n", bank_id, (strcasecmp(operation, "D") == 0) ? "deposited" : "withdraws", amount);
}

void cleanup()
{
    if (shm_db)
        munmap(shm_db, sizeof(AccountDB)); // Detach shared memory
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_NAME);
    unlink(SERVER_FIFO_NAME);
    printf("Sunucu temizlendi, hosca kalin!\n");
}

#include <signal.h>
void sig_handler(int sig)
{
    cleanup();
    printf("Signal received, shutting down...\n");
    exit(0);
}

void process_requests(int server_fifo_fd, const char *client_fifo, int num_clients)
{
    char buf[MAX_BUF];
    char current_client_id[32] = ""; // Store the current client_id for subsequent requests

    printf(" - Received %d clients from %s..\n", num_clients, client_fifo);

    for (int i = 0; i < num_clients; ++i)
    {
        int bytes = read(server_fifo_fd, buf, sizeof(buf) - 1);
        if (bytes <= 0)
        {
            if (bytes == 0)
                printf("EOF reached for client requests.\n");
            else
                perror("Error reading client request");
            break;
        }

        buf[bytes] = '\0';
        char id[32] = "", operation[16] = "";
        int amount = 0;

        // Parse the request
        if (strncmp(buf, "N ", 2) == 0)
        {
            // New account creation
            if (sscanf(buf, "N %s %d", operation, &amount) != 2)
            {
                fprintf(stderr, "Error: Malformed new client request: %s\n", buf);
                continue;
            }
            snprintf(id, sizeof(id), "Client_%d", getpid());
            strncpy(current_client_id, id, sizeof(current_client_id)); // Save the new client_id
        }
        else if (sscanf(buf, "%s %s %d", id, operation, &amount) == 3)
        {
            // Existing account operation
            strncpy(current_client_id, id, sizeof(current_client_id)); // Use the provided bank_id or client_id
        }
        else
        {
            fprintf(stderr, "Error: Malformed request: %s\n", buf);
            continue;
        }

        TellerArgs *args = malloc(sizeof(TellerArgs));
        if (!args)
        {
            perror("malloc");
            continue;
        }

        args->client_id = strdup(current_client_id);
        args->operation = strdup(operation);
        args->amount = amount;
        args->client_fifo_name = strdup(client_fifo);

        if (!args->client_id || !args->operation || !args->client_fifo_name)
        {
            fprintf(stderr, "Error: Memory allocation failed for request arguments.\n");
            free(args->client_id);
            free(args->operation);
            free(args->client_fifo_name);
            free(args);
            continue;
        }

        pid_t pid = Teller((strcasecmp(operation, "deposit") == 0) ? deposit : withdraw, args);
        if (pid > 0)
        {
            printf(" -- Teller PID%d is active serving %s (%s: %d)\n", pid, current_client_id, operation, amount);
            int status;
            waitTeller(pid, &status); // Wait for the Teller to complete
        }
        else
        {
            fprintf(stderr, "Error: Failed to create Teller process.\n");
        }
    }
}

int main()
{
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);

    if (mkfifo(SERVER_FIFO_NAME, 0666) == -1 && errno != EEXIST)
    {
        perror("mkfifo");
        exit(1);
    }

    shm_db = get_shared_db(1);
    bank_sem = get_bank_semaphore(1);
    shm_db->num_accounts = 0;

    FILE *log_file = fopen("AdaBank.bankLog", "w");
    if (log_file)
    {
        fprintf(log_file, "# Adabank Log file updated @%s\n", __TIME__);
        fclose(log_file);
    }

    printf("Adabank is active....\n");
    printf("Waiting for clients @%s...\n", SERVER_FIFO_NAME);

    while (1)
    {
        int server_fifo_fd = open(SERVER_FIFO_NAME, O_RDONLY);
        if (server_fifo_fd == -1)
        {
            perror("open");
            exit(1);
        }

        // Read the initial client info line
        char buf[MAX_BUF];
        int bytes = read(server_fifo_fd, buf, MAX_BUF - 1);
        if (bytes > 0)
        {
            buf[bytes] = '\0';

            char client_fifo[64];
            int num_clients;
            if (sscanf(buf, "%d %s", &num_clients, client_fifo) != 2)
            {
                fprintf(stderr, "Error: Malformed client info: %s\n", buf);
                close(server_fifo_fd);
                continue;
            }

            printf("Received %d clients from %s\n", num_clients, client_fifo);
            process_requests(server_fifo_fd, client_fifo, num_clients);
        }
        close(server_fifo_fd);
    }
    cleanup();
    return 0;
}