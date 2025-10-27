#include "common.h"

// Global değişkenler
static Client clients[MAX_CLIENTS];
static int client_count = 0;
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
static int server_running = 1;

// İş parçacığı havuzu yapıları
typedef struct {
    void (*function)(void *);
    void *argument;
} Task;

typedef struct {
    Task *tasks;
    int front;
    int rear;
    int count;
    int size;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} ThreadPool;

static ThreadPool *pool = NULL;

// İş parçacığı havuzu fonksiyonları
ThreadPool *thread_pool_create(int size) {
    ThreadPool *pool = (ThreadPool *)malloc(sizeof(ThreadPool));
    CHECK_ERROR(!pool, "Thread pool allocation failed");

    pool->tasks = (Task *)malloc(sizeof(Task) * size);
    CHECK_ERROR(!pool->tasks, "Task queue allocation failed");

    pool->size = size;
    pool->count = 0;
    pool->front = 0;
    pool->rear = 0;
    pthread_mutex_init(&pool->mutex, NULL);
    pthread_cond_init(&pool->not_empty, NULL);
    pthread_cond_init(&pool->not_full, NULL);

    return pool;
}

void thread_pool_destroy(ThreadPool *pool) {
    if (pool) {
        pthread_mutex_destroy(&pool->mutex);
        pthread_cond_destroy(&pool->not_empty);
        pthread_cond_destroy(&pool->not_full);
        SAFE_FREE(pool->tasks);
        SAFE_FREE(pool);
    }
}

void thread_pool_add_task(ThreadPool *pool, void (*function)(void *), void *argument) {
    pthread_mutex_lock(&pool->mutex);

    while (pool->count >= pool->size) {
        pthread_cond_wait(&pool->not_full, &pool->mutex);
    }

    Task task = {function, argument};
    pool->tasks[pool->rear] = task;
    pool->rear = (pool->rear + 1) % pool->size;
    pool->count++;

    pthread_cond_signal(&pool->not_empty);
    pthread_mutex_unlock(&pool->mutex);
}

Task thread_pool_get_task(ThreadPool *pool) {
    pthread_mutex_lock(&pool->mutex);

    while (pool->count == 0) {
        pthread_cond_wait(&pool->not_empty, &pool->mutex);
    }

    Task task = pool->tasks[pool->front];
    pool->front = (pool->front + 1) % pool->size;
    pool->count--;

    pthread_cond_signal(&pool->not_full);
    pthread_mutex_unlock(&pool->mutex);

    return task;
}

// İstemci işleme fonksiyonları
void broadcast_message(const Message *msg, int sender_fd) {
    pthread_mutex_lock(&clients_mutex);
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1 && clients[i].socket_fd != sender_fd) {
            send(clients[i].socket_fd, msg, sizeof(Message), 0);
        }
    }
    
    pthread_mutex_unlock(&clients_mutex);
}

void handle_client_message(int client_fd, Message *msg) {
    switch (msg->type) {
        case MSG_TEXT:
            broadcast_message(msg, client_fd);
            break;
            
        case MSG_FILE_INFO:
            // Dosya transfer işlemleri burada implement edilecek
            break;
            
        case MSG_EXIT:
            pthread_mutex_lock(&clients_mutex);
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].socket_fd == client_fd) {
                    clients[i].is_active = 0;
                    SAFE_CLOSE(clients[i].socket_fd);
                    clients[i].socket_fd = -1;
                    client_count--;
                    break;
                }
            }
            pthread_mutex_unlock(&clients_mutex);
            break;
            
        default:
            fprintf(stderr, "Unknown message type received\n");
            break;
    }
}

void *client_handler(void *arg) {
    int client_fd = *((int *)arg);
    free(arg);
    
    // İlk mesaj olarak kullanıcı adını al
    Message msg;
    ssize_t bytes_received = recv(client_fd, &msg, sizeof(Message), 0);
    if (bytes_received <= 0) {
        if (bytes_received == 0) {
            printf("Client disconnected before sending username\n");
        } else {
            perror("recv failed");
        }
        pthread_mutex_lock(&clients_mutex);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].socket_fd == client_fd) {
                clients[i].is_active = 0;
                SAFE_CLOSE(clients[i].socket_fd);
                clients[i].socket_fd = -1;
                client_count--;
                break;
            }
        }
        pthread_mutex_unlock(&clients_mutex);
        return NULL;
    }

    // Kullanıcı adını kaydet
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd == client_fd) {
            strncpy(clients[i].username, msg.sender, MAX_USERNAME_LEN - 1);
            printf("New client connected: %s\n", clients[i].username);
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);

    // Hoş geldin mesajı gönder
    Message welcome_msg = {
        .type = MSG_TEXT
    };
    strncpy(welcome_msg.sender, "Server", MAX_USERNAME_LEN - 1);
    snprintf(welcome_msg.content, BUFFER_SIZE, "Welcome %s! Type /quit to exit, /send <filename> <username> to send a file", msg.sender);
    send(client_fd, &welcome_msg, sizeof(Message), 0);

    // Diğer mesajları işle
    while ((bytes_received = recv(client_fd, &msg, sizeof(Message), 0)) > 0) {
        handle_client_message(client_fd, &msg);
    }
    
    if (bytes_received == 0) {
        printf("Client disconnected: %s\n", clients[client_fd].username);
    } else {
        perror("recv failed");
    }
    
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd == client_fd) {
            clients[i].is_active = 0;
            SAFE_CLOSE(clients[i].socket_fd);
            clients[i].socket_fd = -1;
            client_count--;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
    
    return NULL;
}

void *worker_thread(void *arg) {
    (void)arg;
    while (server_running) {
        Task task = thread_pool_get_task(pool);
        task.function(task.argument);
    }
    return NULL;
}

void init_server(void) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket_fd = -1;
        clients[i].is_active = 0;
        pthread_mutex_init(&clients[i].lock, NULL);
    }
}

void cleanup_server(void) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1) {
            SAFE_CLOSE(clients[i].socket_fd);
            pthread_mutex_destroy(&clients[i].lock);
        }
    }
    pthread_mutex_unlock(&clients_mutex);
    pthread_mutex_destroy(&clients_mutex);
}

void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        printf("\nShutting down server...\n");
        server_running = 0;
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    // Sinyal işleyicisini ayarla
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // Sunucu soketini oluştur
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK_ERROR(server_fd < 0, "Socket creation failed");

    // SO_REUSEADDR seçeneğini etkinleştir
    int opt = 1;
    CHECK_ERROR(setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0,
                "setsockopt failed");

    // Sunucu adresini ayarla
    struct sockaddr_in server_addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(atoi(argv[1]))
    };

    // Soketi bağla
    CHECK_ERROR(bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0,
                "Bind failed");

    // Dinlemeye başla
    CHECK_ERROR(listen(server_fd, 10) < 0, "Listen failed");

    printf("Server listening on port %s...\n", argv[1]);

    // Sunucuyu başlat
    init_server();

    // Thread havuzunu oluştur
    pool = thread_pool_create(THREAD_POOL_SIZE);
    pthread_t worker_threads[THREAD_POOL_SIZE];

    // Çalışan iş parçacıklarını başlat
    for (int i = 0; i < THREAD_POOL_SIZE; i++) {
        THREAD_ERROR_CHECK(pthread_create(&worker_threads[i], NULL, worker_thread, NULL),
                          "Worker thread creation failed");
    }

    // Ana döngü
    while (server_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int *client_fd = malloc(sizeof(int));
        CHECK_ERROR(!client_fd, "Client FD allocation failed");
        
        *client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        
        if (*client_fd < 0) {
            if (errno == EINTR && !server_running) {
                free(client_fd);
                break;
            }
            perror("Accept failed");
            free(client_fd);
            continue;
        }

        pthread_mutex_lock(&clients_mutex);
        if (client_count >= MAX_CLIENTS) {
            fprintf(stderr, "Maximum client limit reached\n");
            SAFE_CLOSE(*client_fd);
            free(client_fd);
        } else {
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].socket_fd == -1) {
                    clients[i].socket_fd = *client_fd;
                    clients[i].is_active = 1;
                    client_count++;
                    thread_pool_add_task(pool, client_handler, client_fd);
                    break;
                }
            }
        }
        pthread_mutex_unlock(&clients_mutex);
    }

    // Temizlik işlemleri
    for (int i = 0; i < THREAD_POOL_SIZE; i++) {
        pthread_join(worker_threads[i], NULL);
    }

    cleanup_server();
    thread_pool_destroy(pool);
    SAFE_CLOSE(server_fd);

    return 0;
} 