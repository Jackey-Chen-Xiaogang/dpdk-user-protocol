#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <assert.h>

#define SERVER_IP "192.168.56.101" // 服务器IP地址
#define SERVER_PORT 2000          // 服务器端口号

int main() {
    int sockfd;
    struct sockaddr_in server;

    // 1. 创建 socket
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket creation failed");
        return -1;
    }

    // 2. 配置服务器地址
    memset(&server, 0, sizeof(server)); // 清空结构体，这是个好习惯
    server.sin_family = AF_INET;
    server.sin_port = htons(SERVER_PORT);
    // 使用 inet_addr 将IP字符串转换为网络地址
    server.sin_addr.s_addr = inet_addr(SERVER_IP);

    // 3. 连接服务器
    if (connect(sockfd, (struct sockaddr*)&server, sizeof(server)) < 0) {
        perror("connection to server failed");
        close(sockfd);
        return -1;
    }
    printf("成功连接到服务器 %s:%d\n", SERVER_IP, SERVER_PORT);

    char buffer[6000];
    int n = recv(sockfd, buffer, 6000, 0);
    if (n != 5000){
        assert(0);
    }

    // 5. 关闭连接
    close(sockfd);
    printf("连接已关闭。\n");
    return 0;
}