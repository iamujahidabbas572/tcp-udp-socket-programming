#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>
#include <sys/select.h>

#define PORT 8080
#define MAX_CLIENTS 30
#define BUFFER_SIZE 4096
#define MAX_HISTORY 100
#define USERNAME_SIZE 50
#define PASSWORD_SIZE 50

typedef struct {
    int socket;
    char username[USERNAME_SIZE];
    char password[PASSWORD_SIZE];
    char status[20];
    int authenticated;
} Client;

typedef struct {
    char message[BUFFER_SIZE];
    char username[USERNAME_SIZE];
    char recipient[USERNAME_SIZE];
    char timestamp[50];
    int is_private;
} MessageHistory;

Client clients[MAX_CLIENTS];
MessageHistory history[MAX_HISTORY];
int history_count = 0;
int client_count = 0;

void log_activity(const char *message) {
    FILE *logfile = fopen("server.log", "a");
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

void add_to_history(const char *username, const char *message, const char *recipient, int is_private) {
    if (history_count >= MAX_HISTORY) {
        memmove(&history[0], &history[1], sizeof(MessageHistory) * (MAX_HISTORY - 1));
        history_count = MAX_HISTORY - 1;
    }
    strncpy(history[history_count].username, username, USERNAME_SIZE - 1);
    strncpy(history[history_count].message, message, BUFFER_SIZE - 1);
    strncpy(history[history_count].recipient, recipient, USERNAME_SIZE - 1);
    history[history_count].is_private = is_private;
    get_timestamp(history[history_count].timestamp, sizeof(history[history_count].timestamp));
    history_count++;
}

int find_client_by_username(const char *username) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated && strcmp(clients[i].username, username) == 0) {
            return i;
        }
    }
    return -1;
}

void send_user_list_to_all() {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof(buffer), "[USERLIST]");
    
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated) {
            char user_info[200];
            snprintf(user_info, sizeof(user_info), "|%s:%s", clients[i].username, clients[i].status);
            strncat(buffer, user_info, sizeof(buffer) - strlen(buffer) - 1);
        }
    }
    
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated) {
            send(clients[i].socket, buffer, strlen(buffer), 0);
        }
    }
}

void send_message_history(int client_socket, int num) {
    char buffer[BUFFER_SIZE];
    int start = (history_count - num < 0) ? 0 : history_count - num;
    
    snprintf(buffer, sizeof(buffer), "\n=== Last %d Messages ===\n", history_count - start);
    send(client_socket, buffer, strlen(buffer), 0);
    
    for (int i = start; i < history_count; i++) {
        if (history[i].is_private) {
            snprintf(buffer, sizeof(buffer), "[%s] [PRIVATE] %s -> %s: %s\n", 
                    history[i].timestamp, history[i].username, history[i].recipient, history[i].message);
        } else {
            snprintf(buffer, sizeof(buffer), "[%s] %s: %s\n", 
                    history[i].timestamp, history[i].username, history[i].message);
        }
        send(client_socket, buffer, strlen(buffer), 0);
    }
}

void broadcast_message(const char *sender, const char *message, int sender_socket) {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof(buffer), "[%s]: %s", sender, message);
    
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated) {
            send(clients[i].socket, buffer, strlen(buffer), 0);
        }
    }
    
    add_to_history(sender, message, "everyone", 0);
}

void send_private_message(int sender_idx, const char *recipient, const char *message) {
    int recipient_idx = find_client_by_username(recipient);
    char buffer[BUFFER_SIZE];
    
    if (recipient_idx == -1) {
        snprintf(buffer, sizeof(buffer), "[ERROR] User '%s' not found or offline\n", recipient);
        send(clients[sender_idx].socket, buffer, strlen(buffer), 0);
        
        char log_msg[200];
        snprintf(log_msg, sizeof(log_msg), "Private message failed: %s -> %s (user not found)", 
                clients[sender_idx].username, recipient);
        log_activity(log_msg);
    } else {
        snprintf(buffer, sizeof(buffer), "[PRIVATE from %s]: %s", clients[sender_idx].username, message);
        send(clients[recipient_idx].socket, buffer, strlen(buffer), 0);
        
        snprintf(buffer, sizeof(buffer), "[PRIVATE to %s]: %s", recipient, message);
        send(clients[sender_idx].socket, buffer, strlen(buffer), 0);
        
        add_to_history(clients[sender_idx].username, message, recipient, 1);
        
        char log_msg[200];
        snprintf(log_msg, sizeof(log_msg), "Private message: %s -> %s", 
                clients[sender_idx].username, recipient);
        log_activity(log_msg);
    }
}

void send_user_list(int client_socket) {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof(buffer), "\n=== Online Users ===\n");
    
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated) {
            char user_info[200];
            snprintf(user_info, sizeof(user_info), "- %s [%s]\n", 
                    clients[i].username, clients[i].status);
            strncat(buffer, user_info, sizeof(buffer) - strlen(buffer) - 1);
        }
    }
    strncat(buffer, "===================\n", sizeof(buffer) - strlen(buffer) - 1);
    send(client_socket, buffer, strlen(buffer), 0);
}

void handle_file_transfer(int sender_idx, const char *recipient, const char *file_data, size_t file_size) {
    int recipient_idx = find_client_by_username(recipient);
    char buffer[BUFFER_SIZE];
    
    if (recipient_idx == -1) {
        snprintf(buffer, sizeof(buffer), "[ERROR] User '%s' not found\n", recipient);
        send(clients[sender_idx].socket, buffer, strlen(buffer), 0);
        return;
    }
    
    snprintf(buffer, sizeof(buffer), "[FILE from %s] Size: %zu bytes\n", 
            clients[sender_idx].username, file_size);
    send(clients[recipient_idx].socket, buffer, strlen(buffer), 0);
    
    send(clients[recipient_idx].socket, file_data, file_size, 0);
    
    snprintf(buffer, sizeof(buffer), "[FILE] Sent successfully to %s\n", recipient);
    send(clients[sender_idx].socket, buffer, strlen(buffer), 0);
    
    char log_msg[200];
    snprintf(log_msg, sizeof(log_msg), "File transfer: %s -> %s (%zu bytes)", 
            clients[sender_idx].username, recipient, file_size);
    log_activity(log_msg);
}

void send_help(int client_socket) {
    char *help = "\n=== Available Commands ===\n"
                 "/msg <user> <text>  - Send private message\n"
                 "/file <user> <path> - Send a file\n"
                 "/status <online/away/busy> - Update status\n"
                 "/history <num>      - Show last N messages\n"
                 "/users              - Show online users\n"
                 "/help               - Show this help\n"
                 "/exit               - Disconnect\n"
                 "=========================\n";
    send(client_socket, help, strlen(help), 0);
}

void broadcast_notification(const char *message, int exclude_socket) {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof(buffer), "[NOTIFICATION] %s", message);
    
    for (int i = 0; i < client_count; i++) {
        if (clients[i].authenticated && clients[i].socket != exclude_socket) {
            send(clients[i].socket, buffer, strlen(buffer), 0);
        }
    }
}

void handle_client_command(int client_idx, char *command) {
    char buffer[BUFFER_SIZE];
    
    if (strncmp(command, "/msg ", 5) == 0) {
        char recipient[USERNAME_SIZE];
        char message[BUFFER_SIZE];
        
        if (sscanf(command + 5, "%s %[^\n]", recipient, message) == 2) {
            send_private_message(client_idx, recipient, message);
        } else {
            snprintf(buffer, sizeof(buffer), "[ERROR] Usage: /msg <user> <message>\n");
            send(clients[client_idx].socket, buffer, strlen(buffer), 0);
        }
        
    } else if (strncmp(command, "/status ", 8) == 0) {
        char status[20];
        sscanf(command + 8, "%s", status);
        strncpy(clients[client_idx].status, status, sizeof(clients[client_idx].status) - 1);
        
        snprintf(buffer, sizeof(buffer), "%s is now %s\n", 
                clients[client_idx].username, status);
        broadcast_notification(buffer, -1);
        send_user_list_to_all();
        log_activity(buffer);
        
    } else if (strncmp(command, "/history", 8) == 0) {
        int num = 10;
        sscanf(command + 9, "%d", &num);
        send_message_history(clients[client_idx].socket, num);
        
    } else if (strcmp(command, "/users") == 0) {
        send_user_list(clients[client_idx].socket);
        
    } else if (strcmp(command, "/help") == 0) {
        send_help(clients[client_idx].socket);
        
    } else if (strcmp(command, "/exit") == 0) {
        snprintf(buffer, sizeof(buffer), "[INFO] Goodbye, %s!\n", clients[client_idx].username);
        send(clients[client_idx].socket, buffer, strlen(buffer), 0);
        close(clients[client_idx].socket);
        clients[client_idx].socket = -1;
        
    } else {
        snprintf(buffer, sizeof(buffer), "[ERROR] Unknown command. Type /help for available commands.\n");
        send(clients[client_idx].socket, buffer, strlen(buffer), 0);
    }
}

int authenticate_client(int client_socket) {
    char username[USERNAME_SIZE];
    char password[PASSWORD_SIZE];
    char buffer[BUFFER_SIZE];
    int valread;
    
    send(client_socket, "Enter username: ", 16, 0);
    valread = recv(client_socket, username, USERNAME_SIZE, 0);
    if (valread <= 0) return 0;
    username[strcspn(username, "\n\r")] = 0;
    
    if (find_client_by_username(username) != -1) {
        send(client_socket, "[ERROR] Username already taken\n", 32, 0);
        close(client_socket);
        return 0;
    }
    
    send(client_socket, "Enter password: ", 16, 0);
    valread = recv(client_socket, password, PASSWORD_SIZE, 0);
    if (valread <= 0) return 0;
    password[strcspn(password, "\n\r")] = 0;
    
    strncpy(clients[client_count].username, username, USERNAME_SIZE - 1);
    strncpy(clients[client_count].password, password, PASSWORD_SIZE - 1);
    strncpy(clients[client_count].status, "online", sizeof(clients[client_count].status) - 1);
    clients[client_count].socket = client_socket;
    clients[client_count].authenticated = 1;
    
    snprintf(buffer, sizeof(buffer), "\n[SUCCESS] Welcome, %s!\n", username);
    send(client_socket, buffer, strlen(buffer), 0);
    send_help(client_socket);
    
    snprintf(buffer, sizeof(buffer), "%s has joined the chat\n", username);
    broadcast_notification(buffer, client_socket);
    
    char log_msg[200];
    snprintf(log_msg, sizeof(log_msg), "User %s connected from socket %d", username, client_socket);
    log_activity(log_msg);
    
    client_count++;
    
    send_user_list_to_all();
    
    return 1;
}

int main() {
    int server_socket, new_socket, max_sd, sd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);
    fd_set readfds;
    char buffer[BUFFER_SIZE];
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket = 0;
        clients[i].authenticated = 0;
    }
    
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == -1) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }
    
    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);
    
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }
    
    if (listen(server_socket, 10) < 0) {
        perror("Listen failed");
        exit(EXIT_FAILURE);
    }
    
    printf("TCP Server listening on port %d...\n", PORT);
    log_activity("TCP Server started");
    
    while (1) {
        FD_ZERO(&readfds);
        FD_SET(server_socket, &readfds);
        max_sd = server_socket;
        
        for (int i = 0; i < client_count; i++) {
            sd = clients[i].socket;
            if (sd > 0) FD_SET(sd, &readfds);
            if (sd > max_sd) max_sd = sd;
        }
        
        select(max_sd + 1, &readfds, NULL, NULL, NULL);
        
        if (FD_ISSET(server_socket, &readfds)) {
            new_socket = accept(server_socket, (struct sockaddr*)&client_addr, &addr_len);
            if (new_socket < 0) {
                perror("Accept failed");
                continue;
            }
            
            printf("New connection from %s:%d\n", 
                   inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
            
            if (client_count < MAX_CLIENTS) {
                authenticate_client(new_socket);
            } else {
                send(new_socket, "[ERROR] Server full\n", 20, 0);
                close(new_socket);
            }
        }
        
        for (int i = 0; i < client_count; i++) {
            sd = clients[i].socket;
            
            if (FD_ISSET(sd, &readfds)) {
                int valread = recv(sd, buffer, BUFFER_SIZE, 0);
                
                if (valread <= 0) {
                    char log_msg[200];
                    snprintf(log_msg, sizeof(log_msg), "User %s disconnected", clients[i].username);
                    log_activity(log_msg);
                    
                    snprintf(buffer, sizeof(buffer), "%s has left the chat\n", clients[i].username);
                    broadcast_notification(buffer, sd);
                    
                    close(sd);
                    clients[i].socket = 0;
                    
                    for (int j = i; j < client_count - 1; j++) {
                        clients[j] = clients[j + 1];
                    }
                    client_count--;
                    i--;
                    
                    send_user_list_to_all();
                } else {
                    buffer[valread] = '\0';
                    buffer[strcspn(buffer, "\n\r")] = 0;
                    
                    if (strlen(buffer) == 0) continue;
                    
                    if (buffer[0] == '/') {
                        handle_client_command(i, buffer);
                    } else {
                        broadcast_message(clients[i].username, buffer, sd);
                    }
                }
            }
        }
    }
    
    close(server_socket);
    return 0;
}
