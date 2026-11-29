#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#define PORT 8080
#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024

typedef struct {
    int socket;
    char username[50];
    int active;
} Client;

Client clients[MAX_CLIENTS];

//  Remove newline
void remove_newline(char *str) {
    str[strcspn(str, "\r\n")] = 0;
}

//  Register User
int register_user(char *username, char *password) {
    FILE *fp = fopen("users.txt", "a+");
    if (!fp) return 0;

    char u[50], p[50];
    rewind(fp);

    while (fscanf(fp, "%49s %49s", u, p) != EOF) {
        if (strcmp(u, username) == 0) {
            fclose(fp);
            return 0;
        }
    }

    fprintf(fp, "%s %s\n", username, password);
    fclose(fp);
    return 1;
}

//  Login Verification
int login_user(char *username, char *password) {
    FILE *fp = fopen("users.txt", "r");
    if (!fp) return 0;

    char u[50], p[50];
    while (fscanf(fp, "%49s %49s", u, p) != EOF) {
        if (strcmp(u, username) == 0 &&
            strcmp(p, password) == 0) {
            fclose(fp);
            return 1;
        }
    }

    fclose(fp);
    return 0;
}

//  Broadcast Message
void broadcast(char *message, int sender_socket) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active &&
            clients[i].socket != sender_socket) {
            send(clients[i].socket, message,
                 strlen(message), 0);
        }
    }
}

//  Send Active Users
void send_active_users(int sock) {
    char list[BUFFER_SIZE];
    snprintf(list, sizeof(list),
             "Active users:\n");

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            strncat(list,
                    clients[i].username,
                    sizeof(list) - strlen(list) - 2);
            strncat(list, "\n",
                    sizeof(list) - strlen(list) - 1);
        }
    }

    send(sock, list, strlen(list), 0);
}

//  Private Message
void private_message(char *sender,
                     char *target,
                     char *msg) {

    char buffer[BUFFER_SIZE];
    int found = 0;

    snprintf(buffer, sizeof(buffer),
             "[Private from %s]: %.900s\n",
             sender, msg);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active &&
            strcmp(clients[i].username, target) == 0) {
            send(clients[i].socket,
                 buffer,
                 strlen(buffer), 0);
            found = 1;
            break;
        }
    }

    if (!found) {
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].active &&
                strcmp(clients[i].username, sender) == 0) {
                send(clients[i].socket,
                     "User not found or not active\n",
                     30, 0);
                break;
            }
        }
    }
}

//  Remove Client 
void remove_client(int index) {
    if (clients[index].active) {

        char msg[BUFFER_SIZE];
        snprintf(msg, sizeof(msg),
                 "%s left the chat\n",
                 clients[index].username);

        close(clients[index].socket);
        clients[index].active = 0;

        broadcast(msg, -1);
    }
}

int main() {

    int server_fd, new_socket;
    struct sockaddr_in address;
    fd_set readfds;
    char buffer[BUFFER_SIZE];

    socklen_t addrlen = sizeof(address);

    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i].active = 0;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == 0) {
        perror("Socket failed");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET,
               SO_REUSEADDR, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd,
        (struct sockaddr *)&address,
        sizeof(address)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd,
        MAX_CLIENTS) < 0) {
        perror("Listen");
        exit(EXIT_FAILURE);
    }

    printf("Chat Server running on port %d\n", PORT);

    while (1) {

        FD_ZERO(&readfds);
        FD_SET(server_fd, &readfds);
        int max_sd = server_fd;

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].active) {
                FD_SET(clients[i].socket, &readfds);
                if (clients[i].socket > max_sd)
                    max_sd = clients[i].socket;
            }
        }

        select(max_sd + 1, &readfds,
               NULL, NULL, NULL);

        if (FD_ISSET(server_fd, &readfds)) {

            new_socket = accept(server_fd,
                                (struct sockaddr *)&address,
                                &addrlen);

            if (new_socket < 0)
                continue;

            send(new_socket,
                 "1.Login\n2.Register\nChoice: ",
                 28, 0);

            recv(new_socket,
                 buffer,
                 BUFFER_SIZE, 0);
            remove_newline(buffer);

            char username[50], password[50];

            if (strcmp(buffer, "2") == 0) {

                send(new_socket,
                     "Username: ", 10, 0);
                recv(new_socket,
                     username, 50, 0);
                remove_newline(username);

                send(new_socket,
                     "Password: ", 10, 0);
                recv(new_socket,
                     password, 50, 0);
                remove_newline(password);

                if (!register_user(username, password)) {
                    send(new_socket,
                         "Username exists\n",
                         16, 0);
                    close(new_socket);
                    continue;
                }

                send(new_socket,
                     "Registered successfully\n",
                     24, 0);
            }

            send(new_socket,
                 "Username: ", 10, 0);
            recv(new_socket,
                 username, 50, 0);
            remove_newline(username);

            send(new_socket,
                 "Password: ", 10, 0);
            recv(new_socket,
                 password, 50, 0);
            remove_newline(password);

            if (!login_user(username, password)) {
                send(new_socket,
                     "Invalid credentials\n",
                     20, 0);
                close(new_socket);
                continue;
            }

            int duplicate = 0;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].active &&
                    strcmp(clients[i].username,
                           username) == 0) {
                    duplicate = 1;
                    break;
                }
            }

            if (duplicate) {
                send(new_socket,
                     "User already logged in\n",
                     23, 0);
                close(new_socket);
                continue;
            }

            int added = 0;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (!clients[i].active) {
                    clients[i].socket = new_socket;
                    strcpy(clients[i].username,
                           username);
                    clients[i].active = 1;
                    added = 1;
                    break;
                }
            }

            if (!added) {
                send(new_socket,
                     "Server full\n",
                     12, 0);
                close(new_socket);
                continue;
            }

            char join_msg[BUFFER_SIZE];
            snprintf(join_msg,
                     sizeof(join_msg),
                     "%s joined the chat\n",
                     username);

            broadcast(join_msg, new_socket);
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {

            int sd = clients[i].socket;

            if (clients[i].active &&
                FD_ISSET(sd, &readfds)) {

                int valread =
                    recv(sd,
                         buffer,
                         BUFFER_SIZE - 1, 0);

                if (valread <= 0) {
                    remove_client(i);
                }
                else {
                    buffer[valread] = '\0';
                    remove_newline(buffer);

                    if (strcmp(buffer, "Bye") == 0) {
                        remove_client(i);
                    }
                    else if (strcmp(buffer,
                                    "/active") == 0) {
                        send_active_users(sd);
                    }
                    else if (buffer[0] == '@') {
                        char target[50],
                             msg[BUFFER_SIZE];

                        sscanf(buffer,
                               "@%49s %[^\n]",
                               target, msg);

                        private_message(
                            clients[i].username,
                            target,
                            msg);
                    }
                    else {
                        char message[BUFFER_SIZE];

                        snprintf(message,
                                 sizeof(message),
                                 "%s: %.900s\n",
                                 clients[i].username,
                                 buffer);

                        broadcast(message, sd);
                    }
                }
            }
        }
    }

    return 0;
}