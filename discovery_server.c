// discovery_server.c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 9000
#define MAX_USERS 100

typedef struct {
    char username[50];
    char password[50];
    char ip[50];
    int port;
} User;

User users[MAX_USERS];
int user_count = 0;

int main() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    char buffer[1024];

    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    bind(server_fd, (struct sockaddr *)&address, sizeof(address));
    listen(server_fd, 5);

    printf("Discovery Server Running on port %d...\n", PORT);

    while (1) {
        new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);

        memset(buffer, 0, 1024);
        read(new_socket, buffer, 1024);

        char command[20];
        sscanf(buffer, "%s", command);

    //    register 
        if (strcmp(command, "REGISTER") == 0) {

            char username[50], password[50], ip[50];
            int port;

            sscanf(buffer, "%*s %s %s %s %d",
                   username, password, ip, &port);

            // Check duplicate
            int exists = 0;
            for (int i = 0; i < user_count; i++) {
                if (strcmp(users[i].username, username) == 0) {
                    exists = 1;
                    break;
                }
            }

            if (exists) {
                write(new_socket, "USER_EXISTS\n", 12);
            } else {
                strcpy(users[user_count].username, username);
                strcpy(users[user_count].password, password);
                strcpy(users[user_count].ip, ip);
                users[user_count].port = port;
                user_count++;

                write(new_socket, "REGISTERED\n", 11);
            }
        }
                // login
        else if (strcmp(command, "LOGIN") == 0) {

            char username[50], password[50];
            sscanf(buffer, "%*s %s %s", username, password);

            int found = 0;

            for (int i = 0; i < user_count; i++) {
                if (strcmp(users[i].username, username) == 0) {

                    found = 1;

                    if (strcmp(users[i].password, password) == 0)
                        write(new_socket, "LOGIN_SUCCESS\n", 14);
                    else
                        write(new_socket, "WRONG_PASSWORD\n", 15);

                    break;
                }
            }

            if (!found)
                write(new_socket, "NOT_FOUND\n", 10);
        }

        // getip 
        else if (strcmp(command, "GETIP") == 0) {

            char username[50];
            sscanf(buffer, "%*s %s", username);

            int found = 0;

            for (int i = 0; i < user_count; i++) {
                if (strcmp(users[i].username, username) == 0) {

                    char response[100];
                    sprintf(response, "%s %d\n",
                            users[i].ip,
                            users[i].port);

                    write(new_socket, response, strlen(response));
                    found = 1;
                    break;
                }
            }

            if (!found)
                write(new_socket, "NOT_FOUND\n", 10);
        }

        close(new_socket);
    }

    return 0;
}