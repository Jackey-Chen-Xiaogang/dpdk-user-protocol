#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

int main() {
    // 1. 创建 socket
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return -1;
    }

    // 2. 服务器地址
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_port = htons(2000);
    server.sin_addr.s_addr = inet_addr("192.168.56.101"); // IP

    // 3. 连接
    if (connect(sockfd, (struct sockaddr*)&server, sizeof(server)) < 0) {
        perror("connect");
        close(sockfd);
        return -1;
    }

    // 4. 发消息
    const char* msg = "hello server\n";
    send(sockfd, msg, strlen(msg), 0);
    char buffer[1024] = {0};
    int valread = read(sockfd, buffer, sizeof(buffer));
    printf("收到服务器回复: %s\n", buffer);
    // 5. 关闭连接
    int ret = close(sockfd);
    if (ret < 0) {
        perror("close");
        return -1;
    }
    return 0;
}
