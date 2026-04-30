all:
	@echo "正在进入 src 目录编译..."
	$(MAKE) -C src
	$(MAKE) -C test

lib :
	$(MAKE) lib -C src

# 清理
clean:
	$(MAKE) -C src clean
	$(MAKE) -C test clean