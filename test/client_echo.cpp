#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SERVER_IP "192.168.56.101" // 服务器IP地址
#define SERVER_PORT 2000          // 服务器端口号
#define BUFFER_SIZE 1024          // 缓冲区大小

int main() {
    int sockfd;
    struct sockaddr_in server;
    char buffer[BUFFER_SIZE];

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

    // 4. 进入循环，持续收发信息
    while (1) {
        // --- 发送部分 ---
        memset(buffer, 0, BUFFER_SIZE); // 清空缓冲区
        printf("客户端> ");             // 打印提示符
        // 从标准输入读取一行
        if (fgets(buffer, BUFFER_SIZE, stdin) == NULL) {
            break; // 如果读取失败（例如遇到EOF），则退出循环
        }

        // 检查用户是否想退出
        // strncasecmp 进行不区分大小写的字符串比较
        if (strncasecmp(buffer, "quit", 4) == 0) {
            printf("正在退出...\n");
            break;
        }

        // 发送消息给服务器
        if (send(sockfd, buffer, strlen(buffer), 0) < 0) {
            perror("send failed");
            break;
        }

        // --- 接收部分 ---
        memset(buffer, 0, BUFFER_SIZE); // 再次清空缓冲区，准备接收
        int valread = read(sockfd, buffer, BUFFER_SIZE - 1);
        if (valread <= 0) {
            if (valread == 0) {
                printf("服务器已断开连接。\n");
            } else {
                perror("read failed");
            }
            break; // 读取失败或服务器断开，退出循环
        }
        printf("服务器> %s", buffer); // 打印服务器的回复
    }

    // 5. 关闭连接
    close(sockfd);
    printf("连接已关闭。\n");
    return 0;
}