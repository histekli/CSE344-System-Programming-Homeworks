#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>
#include <stdbool.h>

typedef struct Buffer
{
    char **lines;             // Buffer verileri
    int capacity;             // Buffer kapasitesi
    int count;                // Mevcut eleman sayısı
    int in;                   // Yazma konumu
    int out;                  // Okuma konumu
    int done;                 // İşlemin tamamlanıp tamamlanmadığını belirtir
    pthread_mutex_t mutex;    // Mutex
    pthread_cond_t not_empty; // Buffer boş değil
    pthread_cond_t not_full;  // Buffer dolu değil
} Buffer;

// Buffer fonksiyon prototipleri
Buffer *buffer_create(int capacity);
void buffer_destroy(Buffer *buffer);
void buffer_put(Buffer *buffer, char *line);
char *buffer_get(Buffer *buffer);
bool buffer_is_empty(Buffer *buffer);
bool buffer_is_full(Buffer *buffer);

// Signals the end of processing. Workers will stop when they encounter a NULL pointer.
void buffer_set_done(Buffer *buffer);
int buffer_is_done(Buffer *buffer);

#endif