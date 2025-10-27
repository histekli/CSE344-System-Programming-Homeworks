#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>

#define NUM_ENGINEERS 3
#define NUM_SATELLITES 15
#define MAX_PRIORITY 5

typedef struct
{
    int id;
    int priority;
    int handled;
    int alive; // *** yeni alan
    sem_t requestHandled;
} SatelliteRequest;

// Priority Queue için basit dizi ve fonksiyonlar
SatelliteRequest *requestQueue[NUM_SATELLITES];
int rqSize = 0;

int availableEngineers = NUM_ENGINEERS;

pthread_mutex_t engineerMutex;
sem_t newRequest;

// Öncelik sıralı ekleme
void addRequestQueue(SatelliteRequest *req)
{
    requestQueue[rqSize++] = req;
    // Bubble-sort ile en yüksek öncelik başa
    for (int i = rqSize - 1; i > 0; --i)
    {
        if (requestQueue[i]->priority > requestQueue[i - 1]->priority)
        {
            SatelliteRequest *temp = requestQueue[i];
            requestQueue[i] = requestQueue[i - 1];
            requestQueue[i - 1] = temp;
        }
    }
}

// Sadece alive requestlerden ilkini çıkar
SatelliteRequest *popRequestQueue()
{
    while (rqSize > 0)
    {
        SatelliteRequest *ret = requestQueue[0];
        for (int i = 1; i < rqSize; ++i)
            requestQueue[i - 1] = requestQueue[i];
        rqSize--;
        if (ret->alive == 1) // *** sadece alive request döndürülüyor
            return ret;
        // değilse, bir sonrakine bak
    }
    return NULL;
}

void *satellite(void *arg)
{
    SatelliteRequest *req = (SatelliteRequest *)arg;
    req->alive = 1; // Başlangıçta aktif
    printf("[SATELLITE] Satellite %d requesting (priority %d)\n", req->id, req->priority);

    pthread_mutex_lock(&engineerMutex);
    addRequestQueue(req);
    sem_post(&newRequest); // Yeni talep var
    pthread_mutex_unlock(&engineerMutex);

    // Timeout ile bekleme
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 5; // 5 saniye timeout

    int res = sem_timedwait(&req->requestHandled, &ts);
    if (res == -1)
    {
        if (errno == ETIMEDOUT)
        {
            pthread_mutex_lock(&engineerMutex);
            if (!req->handled && req->alive)
            {
                printf("[TIMEOUT] Satellite %d timeout 5 second.\n", req->id);
                req->alive = 0; // Artık geçerli değil!
            }
            pthread_mutex_unlock(&engineerMutex);
        }
    }
    return NULL;
}

void *engineer(void *arg)
{
    int eng_id = *((int *)arg);
    int running = 1;
    while (running)
    {
        sem_wait(&newRequest); // Yeni talepleri bekle

        pthread_mutex_lock(&engineerMutex);
        SatelliteRequest *req = popRequestQueue();
        if (req)
        {
            // Zaten timeout olmuşsa atla (çok nadiren burada olabilir)
            if (req->alive == 0)
            {
                pthread_mutex_unlock(&engineerMutex);
                continue;
            }
            availableEngineers--;
            req->handled = 1;
            printf("[ENGINEER %d] Handling Satellite %d (Priority %d)\n", eng_id, req->id, req->priority);
            pthread_mutex_unlock(&engineerMutex);

            // Güncelleme işlemi (1-3 sn)
            sleep(rand() % 3 + 1);

            pthread_mutex_lock(&engineerMutex);
            printf("[ENGINEER %d] Finished Satellite %d\n", eng_id, req->id);
            availableEngineers++;
            pthread_mutex_unlock(&engineerMutex);

            sem_post(&req->requestHandled);
        }
        else
        {
            pthread_mutex_unlock(&engineerMutex);
            running = 0;
        }
    }
    printf("[ENGINEER %d] Exiting...\n", eng_id);
    return NULL;
}

int main()
{
    srand(time(NULL));
    pthread_mutex_init(&engineerMutex, NULL);
    sem_init(&newRequest, 0, 0);

    SatelliteRequest satellites[NUM_SATELLITES];
    pthread_t satThreads[NUM_SATELLITES];

    // Her satellite için semaphore oluştur
    for (int i = 0; i < NUM_SATELLITES; ++i)
    {
        satellites[i].id = i;
        satellites[i].priority = rand() % MAX_PRIORITY + 1;
        satellites[i].handled = 0;
        satellites[i].alive = 1;
        sem_init(&satellites[i].requestHandled, 0, 0);
    }

    // Engineers başlat
    pthread_t engineerThreads[NUM_ENGINEERS];
    int engIds[NUM_ENGINEERS];
    for (int i = 0; i < NUM_ENGINEERS; ++i)
    {
        engIds[i] = i;
        pthread_create(&engineerThreads[i], NULL, engineer, &engIds[i]);
    }

    // Satellites (istekleri hızlı başlatıyoruz)
    for (int i = 0; i < NUM_SATELLITES; ++i)
    {
        pthread_create(&satThreads[i], NULL, satellite, &satellites[i]);
        usleep(100000); // 0.1 saniye gecikme
    }

    // Tüm satellite'ların bitmesini bekle
    for (int i = 0; i < NUM_SATELLITES; ++i)
        pthread_join(satThreads[i], NULL);

    // Mühendislerin çıkabilmesi için "boş istek" gönder
    for (int i = 0; i < NUM_ENGINEERS; ++i)
        sem_post(&newRequest);
    for (int i = 0; i < NUM_ENGINEERS; ++i)
        pthread_join(engineerThreads[i], NULL);

    pthread_mutex_destroy(&engineerMutex);
    sem_destroy(&newRequest);
    for (int i = 0; i < NUM_SATELLITES; ++i)
        sem_destroy(&satellites[i].requestHandled);

    return 0;
}