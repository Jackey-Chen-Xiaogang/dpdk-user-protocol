// 标准输入输出
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

int main(){
    int server_sock, client_sock;
    struct sockaddr_in server_addr;//, client_addr;
    // socklen_t addr_len = sizeof(client_addr);
    char buffer[1024];
    int byte_count;
    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock == -1) {
        perror("socket creation failed");
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;      // IPv4
    server_addr.sin_addr.s_addr = INADDR_ANY; // 监听所有网卡接口
    server_addr.sin_port = htons(2000);    // 绑定端口

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_sock, 1) < 0) {
        perror("listen failed");
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d...\n", 2000);

    client_sock = accept(server_sock, NULL, NULL);
    if (client_sock < 0) {
        perror("accept failed");
        exit(EXIT_FAILURE);
    }
    printf("Client connected!\n");

    while (1) {
        memset(buffer, 0, 1024); 

        byte_count = (int)recv(client_sock, buffer, 1023, 0);
        
        if (byte_count > 0) {
            send(client_sock, buffer, byte_count, 0);
        } else if (byte_count == 0) {
            printf("Client disconnected.\n");
            break; 
        } else {
            perror("read error");
            break;
        }
    }
    return 0;
}