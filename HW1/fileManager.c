#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <dirent.h>
#include <string.h>
#include <time.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdlib.h>

#define handle_error(msg) \
    do { \
        write(STDERR_FILENO, msg, strlen(msg)); \
        write(STDERR_FILENO, ": ", 2); \
        write(STDERR_FILENO, strerror(errno), strlen(strerror(errno))); \
        write(STDERR_FILENO, "\n", 1); \
        exit(1); \
    } while (0)

// String birleştirme ve yazdırma yardımcı fonksiyonu
void write_combined(int fd, const char *str1, const char *str2, const char *str3)
{
    char combined[strlen(str1) + strlen(str2) + strlen(str3) + 1];
    strcpy(combined, str1);
    strcat(combined, str2);
    strcat(combined, str3);
    write(fd, combined, strlen(combined));
}

void write_combined_4(int fd, const char *str1, const char *str2, const char *str3, const char *str4) {
    char combined[strlen(str1) + strlen(str2) + strlen(str3) + strlen(str4) + 1];
    strcpy(combined, str1);
    strcat(combined, str2);
    strcat(combined, str3);
    strcat(combined, str4);
    write(fd, combined, strlen(combined));
}

void log_event(const char *message, const char *name) {
    int fd = open("log.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd == -1) handle_error("open log.txt");

    time_t now;
    time(&now);
    char timestamp[25];
    strftime(timestamp, sizeof(timestamp), "[%Y-%m-%d %H:%M:%S]", localtime(&now));

    // Log mesajını oluştur
    char log_message[256];
    strcpy(log_message, timestamp);
    strcat(log_message, " ");
    strcat(log_message, message);
    strcat(log_message, " \"");
    strcat(log_message, name);
    strcat(log_message, "\"\n");

    write(fd, log_message, strlen(log_message));

    if (close(fd) == -1) handle_error("close log.txt");
}

void createDir(const char *folderName) {
    if (mkdir(folderName, 0777) == -1) {
        if (errno == EEXIST) {
            write_combined(STDERR_FILENO, "Error: Directory \"", folderName, "\" already exists.\n");
            log_event("Error: Directory already exists.", folderName);
        } else {
            handle_error("mkdir");
        }
    } else {
        write_combined(STDOUT_FILENO, "Directory \"", folderName, "\" created successfully.\n");
        log_event("Directory created successfully.", folderName);
    }
}

void createFile(const char *fileName) {
    int fd = open(fileName, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd == -1) {
        if (errno == EEXIST) {
            write_combined(STDERR_FILENO, "Error: File \"", fileName, "\" already exists.\n");
            log_event("Error: File already exists.", fileName);
        } else {
            handle_error("open");
        }
        return;
    }

    time_t now;
    time(&now);
    char timestamp[25];
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", localtime(&now));

    if (write(fd, timestamp, strlen(timestamp)) == -1) handle_error("write");
    if (close(fd) == -1) handle_error("close");

    write_combined(STDOUT_FILENO, "File \"", fileName, "\" created successfully.\n");
    log_event("File created successfully.", fileName);
}

void listDir(const char *folderName) {
    pid_t pid = fork();
    if (pid == -1) handle_error("fork");

    if (pid == 0) {
        DIR *dir = opendir(folderName);
        if (dir == NULL) {
            if (errno == ENOENT) {
                write_combined(STDERR_FILENO, "Error: Directory \"", folderName, "\" not found.\n");
                log_event("Error: Directory not found.", folderName);
                exit(1);
            } else {
                handle_error("opendir");
            }
        }

        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            write(STDOUT_FILENO, entry->d_name, strlen(entry->d_name));
            write(STDOUT_FILENO, "\n", 1);
        }

        if (closedir(dir) == -1) handle_error("closedir");
        log_event("Directory listed.", folderName);
        exit(0);
    } else {
        wait(NULL);
    }
}

void listFilesByExtension(const char *folderName, const char *extension) {
    pid_t pid = fork();
    if (pid == -1) handle_error("fork");

    if (pid == 0) {
        DIR *dir = opendir(folderName);
        if (dir == NULL) {
            if (errno == ENOENT) {
                write_combined(STDERR_FILENO, "Error: Directory \"", folderName, "\" not found.\n");
                log_event("Error: Directory not found.", folderName);
                exit(1);
            } else {
                handle_error("opendir");
            }
        }

        struct dirent *entry;
        int found = 0;
        while ((entry = readdir(dir)) != NULL) {
            if (strstr(entry->d_name, extension) != NULL) {
                write(STDOUT_FILENO, entry->d_name, strlen(entry->d_name));
                write(STDOUT_FILENO, "\n", 1);
                found = 1;
            }
        }

        if (!found) {
            write_combined_4(STDOUT_FILENO, "No files with extension \"", extension, "\" found in \"", folderName);
            write(STDOUT_FILENO, "\".\n", 3);
            log_event("No files with extension found.", folderName);
        } else {
            log_event("Files with extension listed.", folderName);
        }

        if (closedir(dir) == -1) handle_error("closedir");
        exit(0);
    } else {
        wait(NULL);
    }
}

void readFile(const char *fileName) {
    int fd = open(fileName, O_RDONLY);
    if (fd == -1) {
        if (errno == ENOENT) {
            write_combined(STDERR_FILENO, "Error: File \"", fileName, "\" not found.\n");
            log_event("Error: File not found.", fileName);
        } else {
            handle_error("open");
        }
        return;
    }

    char buffer[1024];
    ssize_t bytes_read;
    while ((bytes_read = read(fd, buffer, sizeof(buffer))) > 0) {
        if (write(STDOUT_FILENO, buffer, bytes_read) == -1) handle_error("write");
    }

    if (bytes_read == -1) handle_error("read");
    if (close(fd) == -1) handle_error("close");

    log_event("File read.", fileName);
}

void appendToFile(const char *fileName, const char *newContent) {
    int fd = open(fileName, O_WRONLY | O_APPEND);
    if (fd == -1) {
        if (errno == ENOENT) {
            write_combined(STDERR_FILENO, "Error: File \"", fileName, "\" not found.\n");
            log_event("Error: File not found.", fileName);
        } else {
            write_combined(STDERR_FILENO, "Error: Cannot write to \"", fileName, "\". File is locked or read-only.\n");
            log_event("Error: Cannot write to file. File is locked or read-only.", fileName);
        }
        return;
    }

    struct flock lock;
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    if (fcntl(fd, F_SETLK, &lock) == -1) {
        if (errno == EACCES || errno == EAGAIN) {
            write_combined(STDERR_FILENO, "Error: Cannot write to \"", fileName, "\". File is locked or read-only.\n");
            log_event("Error: Cannot write to file. File is locked or read-only.", fileName);
            close(fd);
            return;
        } else {
            handle_error("fcntl");
        }
    }

    if (write(fd, newContent, strlen(newContent)) == -1) handle_error("write");

    lock.l_type = F_UNLCK;
    if (fcntl(fd, F_SETLK, &lock) == -1) handle_error("fcntl unlock");

    if (close(fd) == -1) handle_error("close");

    log_event("Content appended to file.", fileName);
}

void deleteFile(const char *fileName) {
    pid_t pid = fork();
    if (pid == -1) handle_error("fork");

    if (pid == 0) {
        if (unlink(fileName) == -1) {
            if (errno == ENOENT) {
                write_combined(STDERR_FILENO, "Error: File \"", fileName, "\" not found.\n");
                log_event("Error: File not found.", fileName);
            } else {
                handle_error("unlink");
            }
            exit(1);
        } else {
            write_combined(STDOUT_FILENO, "File \"", fileName, "\" deleted successfully.\n");
            log_event("File deleted successfully.", fileName);
        }
        exit(0);
    } else {
        wait(NULL);
    }
}

void deleteDir(const char *folderName) {
    pid_t pid = fork();
    if (pid == -1) handle_error("fork");

    if (pid == 0) {
        if (rmdir(folderName) == -1) {
            if (errno == ENOTEMPTY) {
                write_combined(STDERR_FILENO, "Error: Directory \"", folderName, "\" is not empty.\n");
                log_event("Error: Directory is not empty.", folderName);
            } else if (errno == ENOENT) {
                write_combined(STDERR_FILENO, "Error: Directory \"", folderName, "\" not found.\n");
                log_event("Error: Directory not found.", folderName);
            } else {
                handle_error("rmdir");
            }
            exit(1);
        } else {
            write_combined(STDOUT_FILENO, "Directory \"", folderName, "\" deleted successfully.\n");
            log_event("Directory deleted.", folderName);
        }
        exit(0);
    } else {
        wait(NULL);
    }
}

// Function to display logs
void showLogs() {
    int fd = open("log.txt", O_RDONLY);
    if (fd == -1) {
        if (errno == ENOENT) {
            char *message = "Log file is empty.\n";
            write(STDOUT_FILENO, message, strlen(message));
            return;
        } else {
            handle_error("open log.txt");
        }
    }

    char buffer[1024];
    ssize_t bytes_read;
    while ((bytes_read = read(fd, buffer, sizeof(buffer))) > 0) {
        if (write(STDOUT_FILENO, buffer, bytes_read) == -1) handle_error("write");
    }

    if (bytes_read == -1) handle_error("read");
    if (close(fd) == -1) handle_error("close");
}

// Function to display help and usage guide
void showHelp() {
    char *help_message =
        "Usage: fileManager <command> [arguments]\n\n"
        "Commands:\n"
        "  createDir \"folderName\"         - Create a new directory\n"
        "  createFile \"fileName\"            - Create a new file\n"
        "  listDir \"folderName\"           - List all files in a directory\n"
        "  listFilesByExtension \"folderName\" \".txt\" - List files with specific extension\n"
        "  readFile \"fileName\"             - Read a file's content\n"
        "  appendToFile \"fileName\" \"new content\"  - Append content to a file\n"
        "  deleteFile \"fileName\"           - Delete a file\n"
        "  deleteDir \"folderName\"         - Delete an empty directory\n"
        "  showLogs                        - Display operation logs\n";

    if (write(STDOUT_FILENO, help_message, strlen(help_message)) == -1) handle_error("write");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        showHelp();
    } else if (strcmp(argv[1], "createDir") == 0 && argc == 3) {
        createDir(argv[2]);
    } else if (strcmp(argv[1], "createFile") == 0 && argc == 3) {
        createFile(argv[2]);
    } else if (strcmp(argv[1], "listDir") == 0 && argc == 3) {
        listDir(argv[2]);
    } else if (strcmp(argv[1], "listFilesByExtension") == 0 && argc == 4) {
        listFilesByExtension(argv[2], argv[3]);
    } else if (strcmp(argv[1], "readFile") == 0 && argc == 3) {
        readFile(argv[2]);
    } else if (strcmp(argv[1], "appendToFile") == 0 && argc == 4) {
        appendToFile(argv[2], argv[3]);
    } else if (strcmp(argv[1], "deleteFile") == 0 && argc == 3) {
        deleteFile(argv[2]);
    } else if (strcmp(argv[1], "deleteDir") == 0 && argc == 3) {
        deleteDir(argv[2]);
    } else if (strcmp(argv[1], "showLogs") == 0 && argc == 2) {
        showLogs();
    } else {
        showHelp();
    }

    return 0;
}