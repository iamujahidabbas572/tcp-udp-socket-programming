#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#define PORT 8081
#define BUFFER_SIZE 2048

int sock_fd;
struct sockaddr_in server_addr;
int running = 1;
char username[50];

void *receive_messages(void *arg) {
    char buffer[BUFFER_SIZE];
    socklen_t addr_len = sizeof(server_addr);
    
    while (running) {
        int n = recvfrom(sock_fd, buffer, BUFFER_SIZE - 1, 0,
                        (struct sockaddr*)&server_addr, &addr_len);
        
        if (n > 0) {
            buffer[n] = '\0';
            printf("%s", buffer);
            fflush(stdout);
        }
    }
    
    return NULL;
}

void send_message(const char *message) {
    sendto(sock_fd, message, strlen(message), 0,
           (struct sockaddr*)&server_addr, sizeof(server_addr));
}

void print_menu() {
    printf("\n=== UDP Chat Menu ===\n");
    printf("1. Send broadcast message\n");
    printf("2. Send private message (/msg <user> <text>)\n");
    printf("3. Update status (/status <online/away/busy>)\n");
    printf("4. View message history (/history <num>)\n");
    printf("5. Help\n");
    printf("6. Exit\n");
    printf("====================\n");
    printf("\nOr just type your message to broadcast\n");
    printf("Use commands starting with / for special actions\n\n");
}

int main() {
    pthread_t recv_thread;
    char buffer[BUFFER_SIZE];
    
    sock_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    
    if (inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr) <= 0) {
        perror("Invalid address");
        exit(EXIT_FAILURE);
    }
    
    printf("=== UDP Chat Client ===\n");
    printf("Enter your username: ");
    fgets(username, sizeof(username), stdin);
    username[strcspn(username, "\n")] = 0;
    
    sprintf(buffer, "REGISTER:%s", username);
    send_message(buffer);
    
    sleep(1);
    
    if (pthread_create(&recv_thread, NULL, receive_messages, NULL) != 0) {
        perror("Thread creation failed");
        exit(EXIT_FAILURE);
    }
    
    pthread_detach(recv_thread);
    
    print_menu();
    
    printf("\n[%s] You are now connected!\n", username);
    printf("Type your messages below:\n\n");
    
    while (running) {
        printf("> ");
        fflush(stdout);
        
        if (fgets(buffer, BUFFER_SIZE, stdin) == NULL) {
            break;
        }
        
        buffer[strcspn(buffer, "\n")] = 0;
        
        if (strlen(buffer) == 0) continue;
        
        if (strcmp(buffer, "/exit") == 0 || strcmp(buffer, "6") == 0) {
            send_message("EXIT");
            running = 0;
            break;
            
        } else if (strcmp(buffer, "/help") == 0 || strcmp(buffer, "5") == 0) {
            send_message("HELP");
            
        } else if (strncmp(buffer, "/msg ", 5) == 0) {
            char recipient[50];
            char message[BUFFER_SIZE / 2];  // Reduced to prevent overflow
            sscanf(buffer + 5, "%s %[^\n]", recipient, message);
            
            char packet[BUFFER_SIZE];
            snprintf(packet, sizeof(packet), "PRIVATE:%s:%s", recipient, message);
            send_message(packet);
            
        } else if (strncmp(buffer, "/status ", 8) == 0) {
            char status[20];
            sscanf(buffer + 8, "%s", status);
            
            char packet[BUFFER_SIZE];
            sprintf(packet, "STATUS:%s", status);
            send_message(packet);
            
        } else if (strncmp(buffer, "/history", 8) == 0) {
            int num = 10;
            sscanf(buffer + 9, "%d", &num);
            
            char packet[BUFFER_SIZE];
            sprintf(packet, "HISTORY:%d", num);
            send_message(packet);
            
        } else if (buffer[0] == '/') {
            printf("[ERROR] Unknown command. Type /help for available commands.\n");
            
        } else {
            char packet[BUFFER_SIZE];
            snprintf(packet, sizeof(packet), "MSG:%s", buffer);
            send_message(packet);
        }
    }
    
    sleep(1);
    close(sock_fd);
    
    printf("\n=== Disconnected ===\n");
    return 0;
}
