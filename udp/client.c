#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#define PORT 8080
#define BUFFER_SIZE 2048

int sock = 0;
int running = 1;

void *receive_messages(void *arg) {
    char buffer[BUFFER_SIZE];
    int valread;
    
    while (running) {
        valread = recv(sock, buffer, BUFFER_SIZE - 1, 0);
        if (valread > 0) {
            buffer[valread] = '\0';
            printf("%s", buffer);
            fflush(stdout);
        } else if (valread == 0) {
            printf("\n[INFO] Server closed the connection.\n");
            running = 0;
            break;
        }
    }
    
    return NULL;
}

void send_file(const char *recipient, const char *filepath) {
    FILE *file = fopen(filepath, "rb");
    if (!file) {
        printf("[ERROR] Cannot open file: %s\n", filepath);
        return;
    }
    
    char buffer[BUFFER_SIZE];
    
    const char *fname = strrchr(filepath, '/');
    if (fname) fname++;
    else fname = filepath;
    
    sprintf(buffer, "/file %s %s", recipient, fname);
    send(sock, buffer, strlen(buffer), 0);
    
    sleep(1);
    
    long file_size;
    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    sprintf(buffer, "FILESIZE:%ld", file_size);
    send(sock, buffer, strlen(buffer), 0);
    
    sleep(1);
    
    size_t bytes_read;
    long total_sent = 0;
    
    while ((bytes_read = fread(buffer, 1, BUFFER_SIZE - 1, file)) > 0) {
        send(sock, buffer, bytes_read, 0);
        total_sent += bytes_read;
        printf("\r[FILE] Sent: %ld/%ld bytes (%.1f%%)", 
               total_sent, file_size, (total_sent * 100.0) / file_size);
        fflush(stdout);
    }
    
    printf("\n[FILE] Transfer complete!\n");
    fclose(file);
}

int main() {
    struct sockaddr_in server_addr;
    pthread_t recv_thread;
    char buffer[BUFFER_SIZE];
    
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }
    
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    
    if (inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr) <= 0) {
        perror("Invalid address");
        exit(EXIT_FAILURE);
    }
    
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection failed");
        exit(EXIT_FAILURE);
    }
    
    printf("=== Connected to Chat Server ===\n");
    
    recv(sock, buffer, BUFFER_SIZE, 0);
    printf("%s", buffer);
    fgets(buffer, BUFFER_SIZE, stdin);
    send(sock, buffer, strlen(buffer), 0);
    
    recv(sock, buffer, BUFFER_SIZE, 0);
    printf("%s", buffer);
    fgets(buffer, BUFFER_SIZE, stdin);
    send(sock, buffer, strlen(buffer), 0);
    
    sleep(1);
    
    if (pthread_create(&recv_thread, NULL, receive_messages, NULL) != 0) {
        perror("Thread creation failed");
        exit(EXIT_FAILURE);
    }
    
    printf("\n=== Chat Started ===\n");
    printf("Type your messages or use commands (type /help for list)\n\n");
    
    while (running) {
        if (fgets(buffer, BUFFER_SIZE, stdin) == NULL) {
            break;
        }
        
        buffer[strcspn(buffer, "\n")] = 0;
        
        if (strlen(buffer) == 0) continue;
        
        if (strcmp(buffer, "/exit") == 0) {
            send(sock, buffer, strlen(buffer), 0);
            running = 0;
            break;
        }
        
        if (strncmp(buffer, "/file ", 6) == 0) {
            char recipient[50], filepath[256];
            sscanf(buffer + 6, "%s %s", recipient, filepath);
            send_file(recipient, filepath);
        } else {
            send(sock, buffer, strlen(buffer), 0);
        }
    }
    
    pthread_cancel(recv_thread);
    pthread_join(recv_thread, NULL);
    close(sock);
    
    printf("\n=== Disconnected ===\n");
    return 0;
}
