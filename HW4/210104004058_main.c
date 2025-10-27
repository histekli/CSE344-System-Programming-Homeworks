// main.c
#define _POSIX_C_SOURCE 200112L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <signal.h>
#include "buffer.h"

#define MAX_LINE_SIZE 1024
int num_workers = 0;

// Worker thread parametreleri
typedef struct
{
    int id;                     // Thread ID
    Buffer *buffer;             // Paylaşılan buffer
    char *search_term;          // Aranacak kelime
    int match_count;            // Bulunan eşleşme sayısı
    pthread_barrier_t *barrier; // Thread senkronizasyonu için bariyer
} ThreadArgs;

// Global değişkenler
volatile sig_atomic_t running = 1; // SIGINT kontrolü için
Buffer *global_buffer = NULL;      // Kaynak temizliği için
ThreadArgs *thread_args = NULL;    // Kaynak temizliği için
pthread_t *worker_threads = NULL;  // Kaynak temizliği için
pthread_barrier_t *barrier = NULL; // Kaynak temizliği için

// Kaynak temizleme fonksiyonu
void cleanup_resources()
{
    if (global_buffer)
    {
        buffer_destroy(global_buffer);
        global_buffer = NULL;
    }

    if (worker_threads)
    {
        free(worker_threads);
        worker_threads = NULL;
    }

    if (thread_args)
    {
        free(thread_args);
        thread_args = NULL;
    }

    if (barrier)
    {
        pthread_barrier_destroy(barrier);
        free(barrier);
        barrier = NULL;
    }
}

// SIGINT işleyicisi
void sigint_handler(int sig)
{
    (void)sig; // Unused parameter warning'ini önlemek için
    printf("\nCtrl+C yakalandı, program kapatılıyor...\n");
    running = 0;

    // Buffer'ı done durumuna getir ki worker threadler çıkabilsin
    if (global_buffer)
    {
        buffer_set_done(global_buffer);
    }
}

// Worker thread fonksiyonu
void *worker_function(void *arg)
{
    ThreadArgs *args = (ThreadArgs *)arg;
    char *line;

    // Buffer'dan satır satır oku ve ara
    while ((line = buffer_get(args->buffer)) != NULL)
    {
        if (strstr(line, args->search_term) != NULL)
        {
            printf("Worker %d: Eşleşme bulundu: %s", args->id, line);
            args->match_count++;
        }
        free(line); // Buffer'dan alınan satırı temizle
    }

    // Bariyerde bekle - tüm threadler işlerini bitirene kadar
    pthread_barrier_wait(args->barrier);

    // Worker 0, özet raporu yazdırsın
    if (args->id == 0)
    {
        int total_matches = 0;
        for (int i = 0; i < num_workers; i++)
        {
            total_matches += thread_args[i].match_count;
        }
        printf("\n--- ÖZET RAPOR ---\n");
        printf("Arama terimi: '%s'\n", args->search_term);
        printf("Toplam eşleşme sayısı: %d\n", total_matches);
        printf("------------------\n");
    }

    return NULL;
}

int main(int argc, char *argv[])
{
    // Komut satırı argümanlarını kontrol et
    if (argc != 5)
    {
        printf("Usage: %s <buffer_size> <num_workers> <log_file> <search_term>\n", argv[0]);
        return EXIT_FAILURE;
    }

    // Argümanları al
    int buffer_size = atoi(argv[1]);
    num_workers = atoi(argv[2]);
    char *log_file = argv[3];
    char *search_term = argv[4];

    // Geçerlilik kontrolü
    if (buffer_size <= 0 || num_workers <= 0)
    {
        printf("Hata: Buffer boyutu ve worker sayısı pozitif olmalıdır.\n");
        return EXIT_FAILURE;
    }

    // SIGINT işleyicisi ayarla
    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    // Log dosyasını aç
    FILE *file = fopen(log_file, "r");
    if (!file)
    {
        perror("Dosya açılamadı");
        return EXIT_FAILURE;
    }

    // Buffer oluştur
    global_buffer = buffer_create(buffer_size);
    if (!global_buffer)
    {
        printf("Buffer oluşturulamadı.\n");
        fclose(file);
        return EXIT_FAILURE;
    }

    // Bariyer oluştur
    barrier = (pthread_barrier_t *)malloc(sizeof(pthread_barrier_t));
    if (pthread_barrier_init(barrier, NULL, num_workers) != 0)
    {
        perror("Bariyer oluşturulamadı");
        buffer_destroy(global_buffer);
        fclose(file);
        return EXIT_FAILURE;
    }

    // Worker threadleri oluştur
    worker_threads = (pthread_t *)malloc(num_workers * sizeof(pthread_t));
    thread_args = (ThreadArgs *)malloc(num_workers * sizeof(ThreadArgs));

    if (!worker_threads || !thread_args)
    {
        printf("Thread kaynakları oluşturulamadı.\n");
        cleanup_resources();
        fclose(file);
        return EXIT_FAILURE;
    }

    // Worker threadlerini başlat
    for (int i = 0; i < num_workers; i++)
    {
        thread_args[i].id = i;
        thread_args[i].buffer = global_buffer;
        thread_args[i].search_term = search_term;
        thread_args[i].match_count = 0;
        thread_args[i].barrier = barrier;

        if (pthread_create(&worker_threads[i], NULL, worker_function, &thread_args[i]) != 0)
        {
            perror("Thread oluşturulamadı");
            running = 0;
            cleanup_resources();
            fclose(file);
            return EXIT_FAILURE;
        }
    }

    // Manager olarak log dosyasını oku ve buffer'a ekle
    char line_buffer[MAX_LINE_SIZE];
    int line_counter = 0; // Satır sayacı

    while (running && fgets(line_buffer, MAX_LINE_SIZE, file) != NULL)
    {
        char *line_copy = strdup(line_buffer);
        if (line_copy)
        {
            buffer_put(global_buffer, line_copy);
            line_counter++; // Satır sayısını artır
        }
    }

    // İşlemin bittiğini bildir
    buffer_set_done(global_buffer);

    // Add EOF marker explicitly
    buffer_put(global_buffer, NULL);

    fclose(file);

    // Worker threadlerin tamamlanmasını bekle
    for (int i = 0; i < num_workers; i++)
    {
        pthread_join(worker_threads[i], NULL);
    }

    // Toplam işlenen satır sayısını yazdır
    printf("\nToplam işlenen satır sayısı: %d\n", line_counter);

    // Kaynakları temizle
    cleanup_resources();

    return EXIT_SUCCESS;
}