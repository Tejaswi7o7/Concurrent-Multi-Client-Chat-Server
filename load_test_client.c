#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <sys/time.h>

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define BUFFER_SIZE 1024

typedef struct {
    int client_id;
    int num_messages;
    const char *server_type;
} ClientArgs;

double get_time_ms() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

void *client_thread(void *arg) {
    ClientArgs *args = (ClientArgs *)arg;
    int sock;
    struct sockaddr_in addr;
    char buf[BUFFER_SIZE];

    sock = socket(AF_INET, SOCK_STREAM, 0);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        return NULL;
    }

    // 1. Receive Welcome
    recv(sock, buf, BUFFER_SIZE, 0);

    // 2. Login Protocol: LOGIN|user|pass
    snprintf(buf, BUFFER_SIZE, "LOGIN|user%d|pass%d\n", args->client_id, args->client_id);
    send(sock, buf, strlen(buf), 0);
    
    // 3. Receive Auth OK
    recv(sock, buf, BUFFER_SIZE, 0);

    // 4. Send Messages and Measure Latency
    char log_name[256];
    snprintf(log_name, sizeof(log_name), "logs/%s_client_%d_latency.csv", args->server_type, args->client_id);
    FILE *f = fopen(log_name, "w");
    fprintf(f, "msg_id,latency_ms\n");

    for (int i = 0; i < args->num_messages; i++) {
        snprintf(buf, BUFFER_SIZE, "MSG %d from client %d\n", i, args->client_id);
        
        double start = get_time_ms();
        send(sock, buf, strlen(buf), 0);
        
        int bytes = recv(sock, buf, BUFFER_SIZE, 0);
        double end = get_time_ms();
        
        if (bytes > 0) {
            fprintf(f, "%d,%.3f\n", i, (end - start));
        }
        usleep(10000); // 10ms gap between messages
    }

    fclose(f);
    close(sock);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        printf("Usage: %s <server_type> <num_clients> <num_msgs>\n", argv[0]);
        return 1;
    }

    char *server_type = argv[1];
    int num_clients = atoi(argv[2]);
    int num_msgs = atoi(argv[3]);

    pthread_t threads[num_clients];
    ClientArgs args[num_clients];

    for (int i = 0; i < num_clients; i++) {
        args[i].client_id = i;
        args[i].num_messages = num_msgs;
        args[i].server_type = server_type;
        pthread_create(&threads[i], NULL, client_thread, &args[i]);
    }

    for (int i = 0; i < num_clients; i++) {
        pthread_join(threads[i], NULL);
    }

    return 0;
}