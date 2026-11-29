#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>

#define PORT 8080
#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024

typedef struct {
    SOCKET socket;
    int id;
    int logged_in;
    char username[50];
} ClientInfo;

ClientInfo clients[MAX_CLIENTS];
int client_count = 0;
int next_id = 1;

CRITICAL_SECTION lock;

void broadcast(char *message, SOCKET sender_socket) {
    EnterCriticalSection(&lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].logged_in && clients[i].socket != sender_socket) {
            send(clients[i].socket, message, strlen(message), 0);
        }
    }
    LeaveCriticalSection(&lock);
}

void send_private(int target_id, char *message) {
    EnterCriticalSection(&lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].id == target_id && clients[i].logged_in) {
            send(clients[i].socket, message, strlen(message), 0);
            break;
        }
    }
    LeaveCriticalSection(&lock);
}

void send_active_clients(SOCKET requester) {
    char list[BUFFER_SIZE];
    strcpy(list, "Active Users:\n");

    EnterCriticalSection(&lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].logged_in) {
            strcat(list, clients[i].username);
            strcat(list, "\n");
        }
    }
    LeaveCriticalSection(&lock);

    send(requester, list, strlen(list), 0);
}

int register_user(char *username, char *password) {
    FILE *file;
    char file_user[50], file_pass[50];

    file = fopen("users.txt", "a+");
    if (file == NULL) return 0;

    rewind(file);
    while (fscanf(file, "%s %s", file_user, file_pass) != EOF) {
        if (strcmp(file_user, username) == 0) {
            fclose(file);
            return -1;
        }
    }

    fprintf(file, "%s %s\n", username, password);
    fclose(file);
    return 1;
}

int login_user(char *username, char *password) {
    FILE *file;
    char file_user[50], file_pass[50];

    file = fopen("users.txt", "r");
    if (file == NULL) return 0;

    while (fscanf(file, "%s %s", file_user, file_pass) != EOF) {
        if (strcmp(file_user, username) == 0) {
            if (strcmp(file_pass, password) == 0) {
                fclose(file);
                return 1;
            } else {
                fclose(file);
                return -1;
            }
        }
    }

    fclose(file);
    return 0;
}

DWORD WINAPI handle_client(LPVOID arg) {
    ClientInfo *clientInfo = (ClientInfo*)arg;
    SOCKET client = clientInfo->socket;
    int my_id = clientInfo->id;

    char *welcome =
    "Welcome!\nType \\register username password OR \\login username password\n";

    send(client, welcome, strlen(welcome), 0);

    char buffer[BUFFER_SIZE];
    char message[BUFFER_SIZE + 100];
    int bytes;

    while ((bytes = recv(client, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes] = '\0';
        buffer[strcspn(buffer, "\r\n")] = 0;

        char username[50], password[50];

        if (!clientInfo->logged_in) {
            if (sscanf(buffer, "\\register %s %s", username, password) == 2) {
                int result = register_user(username, password);

                if (result == 1)
                    send(client, "Registration successful. Now login.\n", 36, 0);
                else if (result == -1)
                    send(client, "Username already exists.\n", 25, 0);
                else
                    send(client, "Registration error.\n", 20, 0);
            }
            else if (sscanf(buffer, "\\login %s %s", username, password) == 2) {
                int result = login_user(username, password);

                if (result == 1) {
                    clientInfo->logged_in = 1;
                    strcpy(clientInfo->username, username);

                    EnterCriticalSection(&lock);
                    for (int i = 0; i < client_count; i++) {
                        if (clients[i].socket == client) {
                            clients[i].logged_in = 1;
                            strcpy(clients[i].username, username);
                            break;
                        }
                    }
                    LeaveCriticalSection(&lock);

                    send(client, "Login successful!\n", 37, 0);
                }
                else if (result == -1)
                    send(client, "Incorrect password.\n", 20, 0);
                else
                    send(client, "User not found.\n", 16, 0);
            }
            else {
                send(client, "Please login or register first.\n", 32, 0);
            }
            continue;
        }

        if (strcmp(buffer, "\\active") == 0) {
            send_active_clients(client);
            continue;
        }

        if (strncmp(buffer, "@client", 7) == 0) {
            int target_id;
            char private_msg[BUFFER_SIZE];

            if (sscanf(buffer, "@client %d %[^\n]", &target_id, private_msg) == 2) {
                sprintf(message, "(Private) %s: %s\n",
                        clientInfo->username, private_msg);
                send_private(target_id, message);
            }
            continue;
        }

        sprintf(message, "%s: %s\n", clientInfo->username, buffer);
        broadcast(message, client);
    }

    EnterCriticalSection(&lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].socket == client) {
            for (int j = i; j < client_count - 1; j++)
                clients[j] = clients[j + 1];
            client_count--;
            break;
        }
    }
    LeaveCriticalSection(&lock);

    closesocket(client);
    free(clientInfo);
    return 0;
}

int main() {
    WSADATA wsa;
    SOCKET server, client;
    struct sockaddr_in server_addr, client_addr;
    int addrlen = sizeof(client_addr);

    WSAStartup(MAKEWORD(2, 2), &wsa);
    InitializeCriticalSection(&lock);

    server = socket(AF_INET, SOCK_STREAM, 0);

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    bind(server, (struct sockaddr*)&server_addr, sizeof(server_addr));
    listen(server, MAX_CLIENTS);

    printf("Threaded Chat Server running on port %d\n", PORT);

    while (1) {
        client = accept(server, (struct sockaddr*)&client_addr, &addrlen);
        if (client == INVALID_SOCKET)
            continue;

        EnterCriticalSection(&lock);
        if (client_count >= MAX_CLIENTS) {
            LeaveCriticalSection(&lock);
            closesocket(client);
            continue;
        }

        ClientInfo *newClient = (ClientInfo*)malloc(sizeof(ClientInfo));
        newClient->socket = client;
        newClient->id = next_id++;
        newClient->logged_in = 0;
        newClient->username[0] = '\0';

        clients[client_count++] = *newClient;
        LeaveCriticalSection(&lock);

        char id_msg[100];
        sprintf(id_msg, "Your ID is Client %d\n", newClient->id);
        send(client, id_msg, strlen(id_msg), 0);

        printf("Client %d connected\n", newClient->id);

        CreateThread(NULL, 0, handle_client, (LPVOID)newClient, 0, NULL);
    }

    closesocket(server);
    DeleteCriticalSection(&lock);
    WSACleanup();
    return 0;
}