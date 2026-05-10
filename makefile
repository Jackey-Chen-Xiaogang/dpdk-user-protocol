# 将 build_server 添加到 all 的依赖中
all: build_server
	@echo "正在进入 src 目录编译..."
	$(MAKE) -C src
	$(MAKE) -C test

lib :
	$(MAKE) lib -C src

# 1. 将目标名从 server 改为 build_server
# 2. 确保依赖的文件名是 server.c
build_server : server.c
	gcc -O3 -g server.c -o server

# 清理
clean:
	$(MAKE) -C src clean
	$(MAKE) -C test clean
	rm -f server