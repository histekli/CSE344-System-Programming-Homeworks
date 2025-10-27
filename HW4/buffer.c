#define _POSIX_C_SOURCE 200112L
#include "buffer.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

// Buffer'ın boş olup olmadığını kontrol eder
bool buffer_is_empty(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);
    bool is_empty = (buffer->count == 0);
    pthread_mutex_unlock(&buffer->mutex);
    return is_empty;
}

// Buffer'ın dolu olup olmadığını kontrol eder
bool buffer_is_full(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);
    bool is_full = (buffer->count == buffer->capacity); // Use 'capacity' instead of 'size'
    pthread_mutex_unlock(&buffer->mutex);
    return is_full;
}
// Yeni bir buffer oluşturma
Buffer *buffer_create(int capacity)
{
    Buffer *buffer = (Buffer *)malloc(sizeof(Buffer));
    if (!buffer)
        return NULL;

    buffer->lines = (char **)malloc(capacity * sizeof(char *));
    if (!buffer->lines)
    {
        free(buffer);
        return NULL;
    }

    buffer->capacity = capacity;
    buffer->count = 0;
    buffer->in = 0;
    buffer->out = 0;
    buffer->done = 0;

    pthread_mutex_init(&buffer->mutex, NULL);
    pthread_cond_init(&buffer->not_full, NULL);
    pthread_cond_init(&buffer->not_empty, NULL);

    return buffer;
}

// Buffer kaynağını temizleme
void buffer_destroy(Buffer *buffer)
{
    if (!buffer)
        return;

    pthread_mutex_lock(&buffer->mutex);

    // Henüz okunmamış satırları temizle
    while (buffer->count > 0)
    {
        char *line = buffer->lines[buffer->out];
        if (line)
            free(line);
        buffer->out = (buffer->out + 1) % buffer->capacity;
        buffer->count--;
    }

    pthread_mutex_unlock(&buffer->mutex);

    // Mutex ve condition değişkenlerini temizle
    pthread_mutex_destroy(&buffer->mutex);
    pthread_cond_destroy(&buffer->not_full);
    pthread_cond_destroy(&buffer->not_empty);

    free(buffer->lines);
    free(buffer);
}

// Buffer'a bir satır ekleme (Producer)
void buffer_put(Buffer *buffer, char *line)
{
    pthread_mutex_lock(&buffer->mutex);

    // Buffer dolu ise bekle
    while (buffer->count == buffer->capacity)
    {
        pthread_cond_wait(&buffer->not_full, &buffer->mutex);
    }

    // Satırı buffer'a ekle
    buffer->lines[buffer->in] = line;
    buffer->in = (buffer->in + 1) % buffer->capacity;
    buffer->count++;

    // Buffer artık boş değil, bekleyen worker'ları uyandır
    pthread_cond_signal(&buffer->not_empty);
    pthread_mutex_unlock(&buffer->mutex);
}

// Buffer'dan bir satır alma (Consumer)
char *buffer_get(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);

    // Buffer boş ve işlem bitmemişse bekle
    while (buffer->count == 0 && !buffer->done)
    {
        pthread_cond_wait(&buffer->not_empty, &buffer->mutex);
    }

    // Buffer boş ve işlem bittiyse NULL dön
    if (buffer->count == 0 && buffer->done)
    {
        pthread_mutex_unlock(&buffer->mutex);
        return NULL;
    }

    // Satırı al
    char *line = buffer->lines[buffer->out];
    buffer->out = (buffer->out + 1) % buffer->capacity;
    buffer->count--;

    // Buffer artık dolu değil, bekleyen manager'ı uyandır
    pthread_cond_signal(&buffer->not_full);
    pthread_mutex_unlock(&buffer->mutex);

    return line;
}

// Manager'ın işinin bittiğini bildirme
void buffer_set_done(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);
    buffer->done = 1;

    // Tüm bekleyen worker'ları uyandır
    pthread_cond_broadcast(&buffer->not_empty);
    pthread_mutex_unlock(&buffer->mutex);
}

// İşlem tamamlandı mı kontrolü
int buffer_is_done(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);
    int done = buffer->done;
    pthread_mutex_unlock(&buffer->mutex);
    return done;
}