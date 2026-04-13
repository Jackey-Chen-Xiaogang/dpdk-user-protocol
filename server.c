#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 2000       // 监听端口
#define BUFFER_SIZE 1024 // 缓冲区大小

int main() {
    int server_fd, client_fd;
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    char buffer[BUFFER_SIZE] = {0};

    // 1. 创建套接字 (IPv4, TCP)
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    // 2. 绑定地址和端口
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY; // 监听所有网卡
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    // 3. 开始监听
    if (listen(server_fd, 3) < 0) {
        perror("listen failed");
        exit(EXIT_FAILURE);
    }

    printf("服务器已启动，等待连接...\n");

    // 4. 接受客户端连接 (阻塞)
    if ((client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
        perror("accept failed");
        exit(EXIT_FAILURE);
    }
    while (1){
        int valread = read(client_fd, buffer, BUFFER_SIZE);
        printf("收到客户端消息: %s\n", buffer);
    }
    // 5. 接收数据
    // 注意：这里收到数据后程序就会直接往下走，不再循环
    int valread = read(client_fd, buffer, BUFFER_SIZE);
    printf("收到客户端消息: %s\n", buffer);

    // 6. 结束
    printf("任务完成，服务端即将退出。\n");
    close(client_fd);
    close(server_fd);

    return 0;
}