#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <semaphore.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>

#define MAX_CLIENTS 100
#define BUFFER_SIZE 1024
#define MAX_USERNAME_LEN 32
#define MAX_FILENAME_LEN 256
#define THREAD_POOL_SIZE 10

// Mesaj tipleri
typedef enum {
    MSG_TEXT,       // Normal metin mesajı
    MSG_FILE_INFO,  // Dosya bilgisi
    MSG_FILE_DATA,  // Dosya verisi
    MSG_COMMAND,    // Komut mesajı
    MSG_EXIT        // Çıkış mesajı
} MessageType;

// Mesaj yapısı
typedef struct {
    MessageType type;
    char sender[MAX_USERNAME_LEN];
    char content[BUFFER_SIZE];
    size_t content_size;
} Message;

// İstemci yapısı
typedef struct {
    int socket_fd;
    char username[MAX_USERNAME_LEN];
    pthread_mutex_t lock;
    int is_active;
} Client;

// Dosya transfer yapısı
typedef struct {
    char filename[MAX_FILENAME_LEN];
    size_t filesize;
    char sender[MAX_USERNAME_LEN];
    char receiver[MAX_USERNAME_LEN];
} FileInfo;

// Hata kontrol makroları
#define CHECK_ERROR(expr, msg) \
    do { \
        if (expr) { \
            perror(msg); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

#define THREAD_ERROR_CHECK(err, msg) \
    do { \
        int _err = err; \
        if (_err != 0) { \
            errno = _err; \
            perror(msg); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

// Güvenli bellek yönetimi makroları
#define SAFE_FREE(ptr) \
    do { \
        if (ptr) { \
            free(ptr); \
            ptr = NULL; \
        } \
    } while (0)

#define SAFE_CLOSE(fd) \
    do { \
        if (fd >= 0) { \
            close(fd); \
            fd = -1; \
        } \
    } while (0)

#endif // COMMON_H 