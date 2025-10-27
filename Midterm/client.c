#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h> // For mkfifo
#include <errno.h>    // For error handling
#include <signal.h>   // For signal handling

#define MAX_BUF 512

char client_fifo[64];

// Signal handler to clean up resources
void cleanup_and_exit(int sig)
{
    unlink(client_fifo);
    printf("Client exiting due to signal %d\n", sig);
    exit(0);
}

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        fprintf(stderr, "Usage: %s <client_file> <server_fifo>\n", argv[0]);
        exit(1);
    }

    const char *client_file = argv[1];
    const char *server_fifo = argv[2];
    char buf[MAX_BUF];

    printf("Reading %s..\n", client_file);

    // Generate a unique client FIFO name
    snprintf(client_fifo, sizeof(client_fifo), "ClientFIFO_%d", getpid());

    // Register signal handler
    signal(SIGINT, cleanup_and_exit);

    // Create the client FIFO
    if (mkfifo(client_fifo, 0666) == -1)
    {
        perror("mkfifo");
        exit(1);
    }

    FILE *file = fopen(client_file, "r");
    if (!file)
    {
        perror("fopen");
        unlink(client_fifo); // Remove FIFO on error
        exit(1);
    }

    int server_fd = open(server_fifo, O_WRONLY);
    if (server_fd == -1)
    {
        fprintf(stderr, "Cannot connect to %s...\n", server_fifo);
        fclose(file);
        unlink(client_fifo); // Remove FIFO on error
        exit(1);
    }

    // Count the number of clients (lines in the file)
    int num_clients = 0;
    while (fgets(buf, sizeof(buf), file))
    {
        num_clients++;
    }
    rewind(file);

    printf("%d clients to connect.. creating clients..\n", num_clients);

    // Send the number of clients and client FIFO name to the server
    char client_info[MAX_BUF];
    snprintf(client_info, sizeof(client_info), "%d %s\n", num_clients, client_fifo);

    if (write(server_fd, client_info, strlen(client_info)) == -1)
    {
        perror("write client info");
        close(server_fd);
        fclose(file);
        unlink(client_fifo);
        exit(1);
    }

    // Send each client request to the server
    while (fgets(buf, sizeof(buf), file))
    {
        buf[strcspn(buf, "\n")] = '\0'; // Remove trailing newline

        printf("Sending request to server: %s\n", buf);

        // Send the request to the server
        if (write(server_fd, buf, strlen(buf)) == -1)
        {
            perror("write request");
            close(server_fd);
            fclose(file);
            unlink(client_fifo);
            exit(1);
        }

        // Read the response from the server
        char response[MAX_BUF];
        int client_fifo_fd = open(client_fifo, O_RDONLY);
        if (client_fifo_fd == -1)
        {
            perror("open client fifo");
            close(server_fd);
            fclose(file);
            unlink(client_fifo);
            exit(1);
        }
        int bytes = read(client_fifo_fd, response, sizeof(response) - 1);
        if (bytes > 0)
        {
            response[bytes] = '\0';
            printf("Server response: %s\n", response);
        }
        close(client_fifo_fd);
    }

    printf("All requests sent to server.\n");

    close(server_fd);
    fclose(file);
    unlink(client_fifo);
    return 0;
}
