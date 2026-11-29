#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <sys/select.h>

#define PORT            8080
#define BUFFER_SIZE     1024
#define FIFO_DIR        "/tmp/chat_fifos"
#define ACTIVE_DB       "active_fork.db"

// signal handling
void sigchld_handler(int s) {
    int saved_errno = errno;
    while(waitpid(-1, NULL, WNOHANG) > 0);
    errno = saved_errno;
}
// verification logic
int check_credentials(char *username, char *password) {
    FILE *fp = fopen("users.txt", "r");
    if (!fp) return 0;

    char user[50], pass[50];
    while (fscanf(fp, "%s %s", user, pass) != EOF) {
        if (strcmp(user, username) == 0 && strcmp(pass, password) == 0) {
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}
int register_user(char *username, char *password) {
    FILE *fp = fopen("users.txt", "a+");
    if (!fp) return 0;

    char user[50], pass[50];
    rewind(fp);
    while (fscanf(fp, "%s %s", user, pass) != EOF) {
        if (strcmp(user, username) == 0) {
            fclose(fp);
            return 0; // Username already exists
        }
    }

    fprintf(fp, "%s %s\n", username, password);
    fclose(fp);
    return 1;
}
// active users list 
int is_active(const char *username){
    FILE *f = fopen(ACTIVE_DB, "r");
    if(!f) return 0;
    char line[128];
    while(fgets(line, sizeof(line), f)){
        line[strcspn(line, "\n")] = 0;
        if(strcmp(line, username) == 0){
            fclose(f);
            return 1;
        }
    }
    fclose(f);
    return 0;
}
void add_active(const char *username){
    if (is_active(username)) return;
    FILE *f = fopen(ACTIVE_DB, "a");
    if (!f) return;
    fprintf(f, "%s\n", username);
    fclose(f);
    printf("[PID %d] Added %s to active users\n", getpid(), username);
}
void remove_active(const char *username){
    FILE *f = fopen(ACTIVE_DB, "r");
    if(!f) return;
    FILE *tmp = fopen("active_fork.tmp", "w");
    if(!tmp){ fclose(f); return; }
    
    char line[128];
    while(fgets(line, sizeof(line), f)){
        line[strcspn(line, "\n")] = 0;
        if (strcmp(line, username) != 0 && strlen(line) > 0){
            fprintf(tmp, "%s\n", line);
        }
    }
    fclose(f);
    fclose(tmp);
    rename("active_fork.tmp", ACTIVE_DB);
    printf("[PID %d] Removed %s from active users\n", getpid(), username);
}
// ipc lohic(fifo)
void send_to_fifo(const char *target_user, const char *msg) {
    char fifo_path[256];
    snprintf(fifo_path, sizeof(fifo_path), "%s/%s", FIFO_DIR, target_user);
    
    int fd = open(fifo_path, O_WRONLY | O_NONBLOCK);
    if (fd != -1) {
        write(fd, msg, strlen(msg));
        close(fd);
    }
}
void broadcast_msg(const char *sender, const char *msg) {
    FILE *f = fopen(ACTIVE_DB, "r");
    if (!f) return;
    
    char target_user[128];
    while(fgets(target_user, sizeof(target_user), f)){
        target_user[strcspn(target_user, "\n")] = 0;
        if (strcmp(target_user, sender) != 0 && strlen(target_user) > 0) {
            send_to_fifo(target_user, msg);
        }
    }
    fclose(f);
}
// client handling
void handle_client(int client_sock) {
    char buffer[BUFFER_SIZE];
    char username[50], password[50];
    int choice;
    int len;

    send(client_sock, "1.Login\n2.Register\nChoice: ", 27, 0);
    len = recv(client_sock, buffer, sizeof(buffer)-1, 0);
    if (len <= 0) exit(0);
    buffer[len] = '\0';
    choice = atoi(buffer);

    send(client_sock, "Username: ", 10, 0);
    len = recv(client_sock, username, sizeof(username)-1, 0);
    if (len <= 0) exit(0);
    username[len] = '\0';
    username[strcspn(username, "\r\n")] = 0;

    send(client_sock, "Password: ", 10, 0);
    len = recv(client_sock, password, sizeof(password)-1, 0);
    if (len <= 0) exit(0);
    password[len] = '\0';
    password[strcspn(password, "\r\n")] = 0;

    if (choice == 1) {
        if (!check_credentials(username, password)) {
            send(client_sock, "Invalid login\n", 14, 0);
            close(client_sock);
            exit(0);
        }
    } else if (choice == 2) {
        if (!register_user(username, password)) {
            send(client_sock, "User already exists\n", 20, 0);
            close(client_sock);
            exit(0);
        }
    } else {
        send(client_sock, "Invalid choice\n", 15, 0);
        close(client_sock);
        exit(0);
    }
    send(client_sock, "Login successful!\n", 18, 0);

    char my_fifo[256];
    snprintf(my_fifo, sizeof(my_fifo), "%s/%s", FIFO_DIR, username);
    mkfifo(my_fifo, 0666);
    
    int fifo_fd = open(my_fifo, O_RDWR | O_NONBLOCK); 
    add_active(username);
    
    char join_msg[BUFFER_SIZE];
    snprintf(join_msg, sizeof(join_msg), "[Server]: %s joined the chat\n", username);
    broadcast_msg(username, join_msg);

    fd_set readfds;
    int max_fd = (client_sock > fifo_fd) ? client_sock : fifo_fd;

    while (1) {
        FD_ZERO(&readfds);
        FD_SET(client_sock, &readfds);
        FD_SET(fifo_fd, &readfds);

        int activity = select(max_fd + 1, &readfds, NULL, NULL, NULL);
        if (activity < 0 && errno != EINTR) break;

        if (FD_ISSET(client_sock, &readfds)) {
            memset(buffer, 0, BUFFER_SIZE);
            len = recv(client_sock, buffer, BUFFER_SIZE - 1, 0);
            if (len <= 0) break; 
            
            buffer[len] = '\0';
            buffer[strcspn(buffer, "\r\n")] = 0;

            if (strcmp(buffer, "/exit") == 0) {
                break;
            } else if (strcmp(buffer, "/active") == 0) {
                FILE *f = fopen(ACTIVE_DB, "r");
                if (f) {
                    send(client_sock, "\n--- Active Users ---\n", 22, 0);
                    char line[128];
                    while(fgets(line, sizeof(line), f)){
                        send(client_sock, line, strlen(line), 0);
                    }
                    send(client_sock, "--------------------\n", 21, 0);
                    fclose(f);
                }
            } else if (strncmp(buffer, "@", 1) == 0) {
                char *space = strchr(buffer, ' ');
                if (space) {
                    *space = 0;
                    char *to_user = buffer + 1;
                    char *msg_body = space + 1;
                    
                    char formatted_msg[BUFFER_SIZE + 100];
                    snprintf(formatted_msg, sizeof(formatted_msg), "[Private from %s]: %s\n", username, msg_body);
                    send_to_fifo(to_user, formatted_msg);
                }
            } else {
                char formatted_msg[BUFFER_SIZE + 100];
                snprintf(formatted_msg, sizeof(formatted_msg), "%s: %s\n", username, buffer);
                broadcast_msg(username, formatted_msg);
            }
        }

        if (FD_ISSET(fifo_fd, &readfds)) {
            memset(buffer, 0, BUFFER_SIZE);
            len = read(fifo_fd, buffer, BUFFER_SIZE - 1);
            if (len > 0) {
                send(client_sock, buffer, len, 0);
            }
        }
    }

    remove_active(username);
    snprintf(join_msg, sizeof(join_msg), "[Server]: %s left the chat\n", username);
    broadcast_msg(username, join_msg);
    
    close(fifo_fd);
    unlink(my_fifo);
    close(client_sock);
    exit(0); 
}

int main() {
    mkdir(FIFO_DIR, 0777);
    
    FILE *f = fopen(ACTIVE_DB, "w");
    if (f) fclose(f);

    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sa, NULL);

    int server_sock, client_sock;
    struct sockaddr_in server_addr;

    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(1);
    }
    
    listen(server_sock, 10);
    printf("Fork Server with Password & FIFOs listening on port %d\n", PORT);

    while (1) {
        client_sock = accept(server_sock, NULL, NULL);
        if (client_sock < 0) continue;

        pid_t pid = fork();

        if (pid == 0) { 
            close(server_sock); 
            handle_client(client_sock);
        } else if (pid > 0) {
            close(client_sock); 
        }
    }
    return 0;
}