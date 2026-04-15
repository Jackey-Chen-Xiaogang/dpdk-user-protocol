# 编译器
CC = gcc

# 输出目录
OUT_DIR = program

# 目标文件
TARGET_SERVER = $(OUT_DIR)/server
TARGET_CLIENT = $(OUT_DIR)/client

# 源码文件
SRC_SERVER = server.c
SRC_CLIENT = client.c

# 编译参数（你如果需要DPDK，在这里加 -ldpdk 等）
CFLAGS = -Wall -Wextra

# 默认目标：全部编译
all: $(OUT_DIR) $(TARGET_SERVER) $(TARGET_CLIENT)

# 创建输出目录
$(OUT_DIR):
	mkdir -p $(OUT_DIR)

# 编译 server
$(TARGET_SERVER): $(SRC_SERVER)
	$(CC) $(CFLAGS) -o $@ $^

# 编译 client
$(TARGET_CLIENT): $(SRC_CLIENT)
	$(CC) $(CFLAGS) -o $@ $^

# 清理
clean:
	rm -rf $(OUT_DIR)

# 声明伪目标
.PHONY: all clean
