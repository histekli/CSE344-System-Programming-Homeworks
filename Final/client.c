#include "common.h"

static int client_socket = -1;
static int running = 1;
static char username[MAX_USERNAME_LEN];
static pthread_t receive_thread;

// Mesaj alma iş parçacığı
void *receive_messages(void *arg) {
    (void)arg;
    Message msg;
    ssize_t bytes_received;
    FILE *receiving_file = NULL;
    size_t remaining_bytes = 0;

    while (running) {
        bytes_received = recv(client_socket, &msg, sizeof(Message), 0);
        if (bytes_received <= 0) {
            if (bytes_received == 0) {
                printf("\nServer disconnected\n");
            } else {
                perror("recv failed");
            }
            running = 0;
            break;
        }

        switch (msg.type) {
            case MSG_TEXT:
                printf("\n%s: %s\n", msg.sender, msg.content);
                break;

            case MSG_FILE_INFO: {
                FileInfo *file_info = (FileInfo *)msg.content;
                printf("\nReceiving file '%s' from %s (%zu bytes)\n",
                       file_info->filename, msg.sender, file_info->filesize);
                
                // Dosyayı oluştur
                char *filename = file_info->filename;
                // Aynı isimde dosya varsa yeni isim oluştur
                int counter = 1;
                char new_filename[MAX_FILENAME_LEN];
                while (access(filename, F_OK) != -1) {
                    char *dot = strrchr(file_info->filename, '.');
                    if (dot) {
                        *dot = '\0';
                        snprintf(new_filename, MAX_FILENAME_LEN, "%s_%d%s",
                                file_info->filename, counter++, dot);
                        *dot = '.';
                    } else {
                        snprintf(new_filename, MAX_FILENAME_LEN, "%s_%d",
                                file_info->filename, counter++);
                    }
                    filename = new_filename;
                }
                
                receiving_file = fopen(filename, "wb");
                if (!receiving_file) {
                    perror("Failed to create file");
                    break;
                }
                remaining_bytes = file_info->filesize;
                break;
            }

            case MSG_FILE_DATA:
                if (receiving_file && remaining_bytes > 0) {
                    size_t written = fwrite(msg.content, 1, msg.content_size, receiving_file);
                    if (written != msg.content_size) {
                        perror("Failed to write file data");
                        fclose(receiving_file);
                        receiving_file = NULL;
                        break;
                    }
                    
                    remaining_bytes -= written;
                    if (remaining_bytes == 0) {
                        printf("\nFile received successfully\n");
                        fclose(receiving_file);
                        receiving_file = NULL;
                    }
                }
                break;

            default:
                fprintf(stderr, "Unknown message type received\n");
                break;
        }
        printf("You: ");
        fflush(stdout);
    }

    if (receiving_file) {
        fclose(receiving_file);
    }
    return NULL;
}

// Dosya gönderme fonksiyonu
int send_file(const char *filename, const char *receiver) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        perror("Failed to open file");
        return -1;
    }

    // Dosya boyutunu hesapla
    fseek(file, 0, SEEK_END);
    size_t filesize = ftell(file);
    fseek(file, 0, SEEK_SET);

    // Dosya bilgisini hazırla
    FileInfo file_info = {
        .filesize = filesize
    };
    strncpy(file_info.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(file_info.sender, username, MAX_USERNAME_LEN - 1);
    strncpy(file_info.receiver, receiver, MAX_USERNAME_LEN - 1);

    // Dosya bilgisini gönder
    Message msg = {
        .type = MSG_FILE_INFO
    };
    strncpy(msg.sender, username, MAX_USERNAME_LEN - 1);
    memcpy(msg.content, &file_info, sizeof(FileInfo));

    if (send(client_socket, &msg, sizeof(Message), 0) < 0) {
        perror("Failed to send file info");
        fclose(file);
        return -1;
    }

    // Dosya içeriğini gönder
    msg.type = MSG_FILE_DATA;
    size_t remaining = filesize;
    while (remaining > 0) {
        size_t to_read = remaining < BUFFER_SIZE ? remaining : BUFFER_SIZE;
        size_t bytes_read = fread(msg.content, 1, to_read, file);
        if (bytes_read <= 0) break;

        msg.content_size = bytes_read;
        if (send(client_socket, &msg, sizeof(Message), 0) < 0) {
            perror("Failed to send file data");
            fclose(file);
            return -1;
        }

        remaining -= bytes_read;
    }

    fclose(file);
    return 0;
}

void cleanup(void) {
    running = 0;
    if (receive_thread) {
        pthread_join(receive_thread, NULL);
    }
    SAFE_CLOSE(client_socket);
}

void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        printf("\nDisconnecting from server...\n");
        Message msg = {
            .type = MSG_EXIT
        };
        strncpy(msg.sender, username, MAX_USERNAME_LEN - 1);
        send(client_socket, &msg, sizeof(Message), 0);
        cleanup();
        exit(EXIT_SUCCESS);
    }
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    // Sinyal işleyicisini ayarla
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // Kullanıcı adını al
    printf("Enter your username: ");
    if (fgets(username, MAX_USERNAME_LEN, stdin) == NULL) {
        fprintf(stderr, "Failed to read username\n");
        exit(EXIT_FAILURE);
    }
    username[strcspn(username, "\n")] = 0;

    // Sunucuya bağlan
    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    CHECK_ERROR(client_socket < 0, "Socket creation failed");

    struct sockaddr_in server_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(atoi(argv[2]))
    };

    CHECK_ERROR(inet_pton(AF_INET, argv[1], &server_addr.sin_addr) <= 0,
                "Invalid address");

    CHECK_ERROR(connect(client_socket, (struct sockaddr *)&server_addr,
                       sizeof(server_addr)) < 0,
                "Connection failed");

    printf("Connected to server at %s:%s\n", argv[1], argv[2]);

    // Mesaj alma iş parçacığını başlat
    THREAD_ERROR_CHECK(pthread_create(&receive_thread, NULL, receive_messages, NULL),
                      "Failed to create receive thread");

    // Ana mesajlaşma döngüsü
    char input[BUFFER_SIZE];
    printf("You: ");
    fflush(stdout);

    while (running && fgets(input, BUFFER_SIZE, stdin) != NULL) {
        input[strcspn(input, "\n")] = 0;

        // Çıkış komutu
        if (strcmp(input, "/quit") == 0) {
            signal_handler(SIGINT);
            break;
        }

        // Dosya gönderme komutu
        if (strncmp(input, "/send ", 6) == 0) {
            char *filename = strtok(input + 6, " ");
            char *receiver = strtok(NULL, " ");

            if (!filename || !receiver) {
                printf("Usage: /send <filename> <receiver>\n");
            } else {
                if (send_file(filename, receiver) == 0) {
                    printf("File sent successfully\n");
                }
            }
        } else {
            // Normal metin mesajı
            Message msg = {
                .type = MSG_TEXT,
                .content_size = strlen(input)
            };
            strncpy(msg.sender, username, MAX_USERNAME_LEN - 1);
            strncpy(msg.content, input, BUFFER_SIZE - 1);

            if (send(client_socket, &msg, sizeof(Message), 0) < 0) {
                perror("Failed to send message");
                break;
            }
        }

        printf("You: ");
        fflush(stdout);
    }

    cleanup();
    return 0;
} 