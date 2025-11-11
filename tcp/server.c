#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>

#define PORT 8081
#define BUFFER_SIZE 2048
#define MAX_CLIENTS 30
#define USERNAME_SIZE 50
#define MAX_HISTORY 100

typedef struct {
    struct sockaddr_in addr;
    char username[USERNAME_SIZE];
    char status[20];
    time_t last_seen;
    int active;
} UDPClient;

typedef struct {
    char message[BUFFER_SIZE];
    char username[USERNAME_SIZE];
    char timestamp[50];
} MessageHistory;

UDPClient clients[MAX_CLIENTS];
MessageHistory history[MAX_HISTORY];
int client_count = 0;
int history_count = 0;

void log_activity(const char *message) {
    FILE *logfile = fopen("udp_server.log", "a");
    if (logfile) {
        time_t now = time(NULL);
        char *timestamp = ctime(&now);
        timestamp[strlen(timestamp) - 1] = '\0';
        fprintf(logfile, "[%s] %s\n", timestamp, message);
        fclose(logfile);
    }
}

void get_timestamp(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", t);
}

void add_to_history(const char *username, const char *message) {
    if (history_count >= MAX_HISTORY) {
        memmove(&history[0], &history[1], sizeof(MessageHistory) * (MAX_HISTORY - 1));
        history_count = MAX_HISTORY - 1;
    }
    strcpy(history[history_count].username, username);
    strcpy(history[history_count].message, message);
    get_timestamp(history[history_count].timestamp, sizeof(history[history_count].timestamp));
    history_count++;
}

int find_client_by_addr(struct sockaddr_in *addr) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].addr.sin_addr.s_addr == addr->sin_addr.s_addr &&
            clients[i].addr.sin_port == addr->sin_port) {
            return i;
        }
    }
    return -1;
}

int find_client_by_username(const char *username) {
    for (int i = 0; i < client_count; i++) {
        if (strcmp(clients[i].username, username) == 0 && clients[i].active) {
            return i;
        }
    }
    return -1;
}

void broadcast_message(int server_socket, const char *message, struct sockaddr_in *exclude) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].active) {
            if (exclude == NULL || 
                clients[i].addr.sin_addr.s_addr != exclude->sin_addr.s_addr ||
                clients[i].addr.sin_port != exclude->sin_port) {
                
                sendto(server_socket, message, strlen(message), 0,
                       (struct sockaddr*)&clients[i].addr, sizeof(clients[i].addr));
            }
        }
    }
}

void send_history(int server_socket, struct sockaddr_in *client_addr, int num) {
    char buffer[BUFFER_SIZE * 2];  // Increased size
    int start = (history_count - num < 0) ? 0 : history_count - num;
    
    snprintf(buffer, sizeof(buffer), "\n=== Last %d Messages ===\n", history_count - start);
    sendto(server_socket, buffer, strlen(buffer), 0,
           (struct sockaddr*)client_addr, sizeof(*client_addr));
    
    usleep(50000);
    
    for (int i = start; i < history_count; i++) {
        snprintf(buffer, sizeof(buffer), "[%s] %s: %s\n", 
                history[i].timestamp, history[i].username, history[i].message);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)client_addr, sizeof(*client_addr));
        usleep(50000);
    }
}

void handle_register(int server_socket, struct sockaddr_in *client_addr, const char *username) {
    char buffer[BUFFER_SIZE];
    int idx = find_client_by_addr(client_addr);
    
    if (idx == -1) {
        if (client_count >= MAX_CLIENTS) {
            sprintf(buffer, "[ERROR] Server full\n");
            sendto(server_socket, buffer, strlen(buffer), 0,
                   (struct sockaddr*)client_addr, sizeof(*client_addr));
            return;
        }
        
        clients[client_count].addr = *client_addr;
        strcpy(clients[client_count].username, username);
        strcpy(clients[client_count].status, "online");
        clients[client_count].last_seen = time(NULL);
        clients[client_count].active = 1;
        client_count++;
        
        sprintf(buffer, "[SUCCESS] Welcome to UDP chat, %s!\n", username);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)client_addr, sizeof(*client_addr));
        
        sprintf(buffer, "[NOTIFICATION] %s joined the chat (UDP)\n", username);
        broadcast_message(server_socket, buffer, client_addr);
        
        char log_msg[BUFFER_SIZE];
        sprintf(log_msg, "User %s registered via UDP", username);
        log_activity(log_msg);
    } else {
        clients[idx].last_seen = time(NULL);
        clients[idx].active = 1;
        sprintf(buffer, "[INFO] Welcome back, %s!\n", username);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)client_addr, sizeof(*client_addr));
    }
}

void handle_status_update(int server_socket, int client_idx, const char *status) {
    char buffer[BUFFER_SIZE];
    strcpy(clients[client_idx].status, status);
    
    sprintf(buffer, "[STATUS] %s is now %s\n", clients[client_idx].username, status);
    broadcast_message(server_socket, buffer, NULL);
    log_activity(buffer);
}

void handle_private_message(int server_socket, int sender_idx, const char *data) {
    char recipient[USERNAME_SIZE];
    char message[BUFFER_SIZE];
    char buffer[BUFFER_SIZE * 2];  // Increased size
    
    sscanf(data, "%s %[^\n]", recipient, message);
    
    int recipient_idx = find_client_by_username(recipient);
    
    if (recipient_idx == -1) {
        snprintf(buffer, sizeof(buffer), "[ERROR] User '%s' not found\n", recipient);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)&clients[sender_idx].addr, sizeof(clients[sender_idx].addr));
    } else {
        snprintf(buffer, sizeof(buffer), "[PRIVATE from %s]: %s\n", clients[sender_idx].username, message);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)&clients[recipient_idx].addr, sizeof(clients[recipient_idx].addr));
        
        snprintf(buffer, sizeof(buffer), "[PRIVATE to %s]: %s\n", recipient, message);
        sendto(server_socket, buffer, strlen(buffer), 0,
               (struct sockaddr*)&clients[sender_idx].addr, sizeof(clients[sender_idx].addr));
    }
}

void send_help(int server_socket, struct sockaddr_in *client_addr) {
    char *help = "\n=== UDP Chat Commands ===\n"
                 "REGISTER:<username> - Register/login\n"
                 "MSG:<message>       - Broadcast message\n"
                 "PRIVATE:<user>:<msg> - Private message\n"
                 "STATUS:<status>     - Update status\n"
                 "HISTORY:<num>       - Show history\n"
                 "HELP                - Show commands\n"
                 "EXIT                - Disconnect\n"
                 "========================\n";
    
    sendto(server_socket, help, strlen(help), 0,
           (struct sockaddr*)client_addr, sizeof(*client_addr));
}

int main() {
    int server_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);
    char buffer[BUFFER_SIZE];
    
    server_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (server_socket < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);
    
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }
    
    printf("UDP Server listening on port %d...\n", PORT);
    log_activity("UDP Server started");
    
    while (1) {
        int n = recvfrom(server_socket, buffer, BUFFER_SIZE - 1, 0,
                        (struct sockaddr*)&client_addr, &addr_len);
        
        if (n < 0) {
            perror("Receive failed");
            continue;
        }
        
        buffer[n] = '\0';
        buffer[strcspn(buffer, "\n")] = 0;
        
        int client_idx = find_client_by_addr(&client_addr);
        
        if (strncmp(buffer, "REGISTER:", 9) == 0) {
            char username[USERNAME_SIZE];
            sscanf(buffer + 9, "%s", username);
            handle_register(server_socket, &client_addr, username);
            
        } else if (strcmp(buffer, "HELP") == 0) {
            send_help(server_socket, &client_addr);
            
        } else if (client_idx == -1) {
            char response[] = "[ERROR] Please register first: REGISTER:<username>\n";
            sendto(server_socket, response, strlen(response), 0,
                   (struct sockaddr*)&client_addr, sizeof(client_addr));
                   
        } else {
            clients[client_idx].last_seen = time(NULL);
            
            if (strncmp(buffer, "MSG:", 4) == 0) {
                char message[BUFFER_SIZE];
                strcpy(message, buffer + 4);
                
                add_to_history(clients[client_idx].username, message);
                
                char broadcast[BUFFER_SIZE * 2];  // Increased size
                snprintf(broadcast, sizeof(broadcast), "[%s]: %s\n", clients[client_idx].username, message);
                broadcast_message(server_socket, broadcast, &client_addr);
                
                sendto(server_socket, broadcast, strlen(broadcast), 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));
                
            } else if (strncmp(buffer, "PRIVATE:", 8) == 0) {
                handle_private_message(server_socket, client_idx, buffer + 8);
                
            } else if (strncmp(buffer, "STATUS:", 7) == 0) {
                char status[20];
                sscanf(buffer + 7, "%s", status);
                handle_status_update(server_socket, client_idx, status);
                
            } else if (strncmp(buffer, "HISTORY:", 8) == 0) {
                int num = 10;
                sscanf(buffer + 8, "%d", &num);
                send_history(server_socket, &client_addr, num);
                
            } else if (strcmp(buffer, "EXIT") == 0) {
                clients[client_idx].active = 0;
                
                char msg[BUFFER_SIZE];
                sprintf(msg, "[NOTIFICATION] %s left the chat\n", 
                        clients[client_idx].username);
                broadcast_message(server_socket, msg, NULL);
                
                char response[] = "[INFO] Goodbye!\n";
                sendto(server_socket, response, strlen(response), 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));
                
                char log_msg[BUFFER_SIZE];
                sprintf(log_msg, "User %s disconnected", clients[client_idx].username);
                log_activity(log_msg);
                
            } else {
                char response[] = "[ERROR] Unknown command. Send HELP for commands.\n";
                sendto(server_socket, response, strlen(response), 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));
            }
        }
    }
    
    close(server_socket);
    return 0;
}
