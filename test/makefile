# 编译器（C++ 用 g++）
CC = g++

# 输出目录
OUT_DIR = program

# 获取当前目录下所有 .cpp 文件
SRCS := $(wildcard *.cpp)

# 把 .cpp 文件替换成 program/xxx 可执行文件
TARGETS := $(patsubst %.cpp,$(OUT_DIR)/%,$(SRCS))

# 编译参数
CFLAGS = -Wall -Wextra -std=c++11
LDFLAGS = -I/usr/local/include -L/usr/local/lib -lhdr_histogram

# 默认目标
all: $(OUT_DIR) $(TARGETS)

# 创建输出目录
$(OUT_DIR):
	mkdir -p $(OUT_DIR)

# 编译规则：每个 .cpp 生成对应可执行文件
$(OUT_DIR)/%: %.cpp
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# 清理
clean:
	rm -rf $(OUT_DIR)

# 伪目标
.PHONY: all clean
