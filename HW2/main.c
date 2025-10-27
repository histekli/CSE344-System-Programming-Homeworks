#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <string.h>
#include <errno.h>

#define FIFO1 "/tmp/fifo1"
#define FIFO2 "/tmp/fifo2"
#define LOG_FILE "/tmp/daemon.log"
#define TIMEOUT_SECONDS 30

static int child_count = 0;
static int counter = 0;
static pid_t child_pids[2];
static time_t start_times[2];

// Log function to write messages to the log file
void write_log(const char *message)
{
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0)
    {
        time_t now = time(NULL);
        char time_str[26];
        ctime_r(&now, time_str);
        time_str[24] = '\0'; // Remove newline character

        char log_entry[256];
        snprintf(log_entry, sizeof(log_entry), "[%s] %s\n", time_str, message);
        write(fd, log_entry, strlen(log_entry));
        close(fd);
    }
}

// Create a daemon process
void create_daemon()
{
    pid_t pid = fork();

    if (pid < 0)
    {
        write_log("Daemon creation failed");
        exit(EXIT_FAILURE);
    }

    if (pid > 0)
    {
        exit(EXIT_SUCCESS); // Parent process exits
    }

    umask(0); // Reset file mode creation mask

    if (setsid() < 0)
    {
        write_log("setsid failed");
        exit(EXIT_FAILURE);
    }

    if (chdir("/") < 0)
    {
        write_log("chdir failed");
        exit(EXIT_FAILURE);
    }

    // Close standard file descriptors
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
}

// SIGCHLD signal handler to handle child process termination
void sigchld_handler(int sig)
{
    pid_t pid;
    int status;

    while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
    {
        char log_msg[100];
        snprintf(log_msg, sizeof(log_msg), "Child process %d terminated with status %d",
                 pid, WEXITSTATUS(status));
        write_log(log_msg);
        counter += 2; // Increment counter for each terminated child
    }
}

// SIGTERM signal handler to handle termination signal
void sigterm_handler(int sig)
{
    write_log("Received SIGTERM, shutting down...");
    // Cleanup FIFO files
    unlink(FIFO1);
    unlink(FIFO2);
    exit(EXIT_SUCCESS);
}

// SIGUSR1 signal handler for custom actions
void sigusr1_handler(int sig)
{
    write_log("Received SIGUSR1, performing custom action...");
    // Add any custom action here
}

// SIGHUP signal handler for reloading configuration
void sighup_handler(int sig)
{
    write_log("Received SIGHUP, reloading configuration...");
    // Add configuration reload logic here
}

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        fprintf(stderr, "Usage: %s num1 num2\n", argv[0]);
        exit(1);
    }

    // Create FIFO files
    if (mkfifo(FIFO1, 0666) == -1 && errno != EEXIST)
    {
        perror("mkfifo FIFO1");
        exit(1);
    }
    if (mkfifo(FIFO2, 0666) == -1 && errno != EEXIST)
    {
        perror("mkfifo FIFO2");
        exit(1);
    }

    // Create the daemon process
    create_daemon();

    // Set up signal handlers
    signal(SIGCHLD, sigchld_handler);
    signal(SIGTERM, sigterm_handler);
    signal(SIGUSR1, sigusr1_handler);
    signal(SIGHUP, sighup_handler);

    // First child process
    pid_t child1 = fork();
    if (child1 == 0)
    {
        // Open FIFO1 for reading
        int fd1 = open(FIFO1, O_RDONLY);
        if (fd1 == -1)
        {
            write_log("Child 1: Failed to open FIFO1");
            exit(1);
        }

        int num1, num2;
        // Read two integers from FIFO1
        if (read(fd1, &num1, sizeof(int)) <= 0 || read(fd1, &num2, sizeof(int)) <= 0)
        {
            write_log("Child 1: Failed to read from FIFO1");
            close(fd1);
            exit(1);
        }
        close(fd1);

        // Determine the larger number
        int larger = (num1 > num2) ? num1 : num2;

        // Open FIFO2 for writing
        int fd2 = open(FIFO2, O_WRONLY);
        if (fd2 == -1)
        {
            write_log("Child 1: Failed to open FIFO2");
            exit(1);
        }

        // Write the larger number to FIFO2
        if (write(fd2, &larger, sizeof(int)) <= 0)
        {
            write_log("Child 1: Failed to write to FIFO2");
            close(fd2);
            exit(1);
        }
        close(fd2);

        sleep(10); // Simulate some processing delay
        exit(0);
    }

    // Second child process
    pid_t child2 = fork();
    if (child2 == 0)
    {
        // Open FIFO2 for reading
        int fd2 = open(FIFO2, O_RDONLY);
        if (fd2 == -1)
        {
            write_log("Child 2: Failed to open FIFO2");
            exit(1);
        }

        int larger;
        // Read the larger number from FIFO2
        if (read(fd2, &larger, sizeof(int)) <= 0)
        {
            write_log("Child 2: Failed to read from FIFO2");
            close(fd2);
            exit(1);
        }
        close(fd2);

        // Log the larger number
        char log_msg[100];
        snprintf(log_msg, sizeof(log_msg), "Larger number is: %d", larger);
        write_log(log_msg);

        sleep(10); // Simulate some processing delay
        exit(0);
    }

    // Parent process
    if (child1 > 0 && child2 > 0)
    {
        child_pids[0] = child1;
        child_pids[1] = child2;
        start_times[0] = start_times[1] = time(NULL);
        child_count = 2;

        // Write numbers to FIFO1
        int fd1 = open(FIFO1, O_WRONLY);
        if (fd1 == -1)
        {
            write_log("Parent: Failed to open FIFO1");
            exit(1);
        }

        int num1 = atoi(argv[1]);
        int num2 = atoi(argv[2]);
        if (write(fd1, &num1, sizeof(int)) <= 0 || write(fd1, &num2, sizeof(int)) <= 0)
        {
            write_log("Parent: Failed to write to FIFO1");
            close(fd1);
            exit(1);
        }
        close(fd1);

        // Main loop
        while (counter < child_count * 2)
        {
            write_log("proceeding...");
            sleep(2);

            // Timeout check for child processes
            time_t current_time = time(NULL);
            for (int i = 0; i < child_count; i++)
            {
                if (child_pids[i] > 0 &&
                    current_time - start_times[i] > TIMEOUT_SECONDS)
                {
                    kill(child_pids[i], SIGTERM);
                    write_log("Process timeout, terminated");
                    child_pids[i] = -1;
                }
            }
        }

        // Cleanup FIFO files
        unlink(FIFO1);
        unlink(FIFO2);
    }

    return 0;
}