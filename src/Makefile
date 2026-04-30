# SPDX-License-Identifier: BSD-3-Clause
# Copyright(c) 2010-2014 Intel Corporation
CXX = g++
APP = main
# 动态库名称
LIB_NAME = libmynet.so
OUT_DIR = ..

SRCS-y := main.cpp utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp posix/epoll.cpp
# 编译动态库使用的源文件（排除main.cpp，只保留库代码）
LIB_SRCS := utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp posix/epoll.cpp

DEPEND := main.cpp dpdkburst.hpp protocol.hpp infra/mempool.hpp utils.hpp interface.hpp \
infra/timer.hpp posix/socket.hpp posix/fd.hpp infra/ringbuffer.hpp server.hpp \
protocol/tcp.hpp posix/epoll.hpp infra/SafeUnorderedSet.hpp infra/SafeMap.hpp interface.h

PKGCONF ?= pkg-config

ifneq ($(shell $(PKGCONF) --exists libdpdk && echo 0),0)
$(error "no installation of DPDK found")
endif

# 默认目标：编译可执行文件 + 动态库
all: shared lib
.PHONY: shared static lib clean

# 可执行文件编译
shared: $(OUT_DIR)/$(APP)-shared
	ln -sf $(APP)-shared $(OUT_DIR)/$(APP)
static: $(OUT_DIR)/$(APP)-static
	ln -sf $(APP)-static $(OUT_DIR)/$(APP)

# 新增：动态库目标
lib: $(OUT_DIR)/$(LIB_NAME)

PC_FILE := $(shell $(PKGCONF) --path libdpdk 2>/dev/null)

# 编译选项：C++23、调试、ASAN、DPDK 相关
CFLAGS += -O0 -g $(shell $(PKGCONF) --cflags libdpdk) -std=c++23
CFLAGS += -fno-omit-frame-pointer
CFLAGS += -DALLOW_EXPERIMENTAL_API -Wall -Wextra -Werror -Wconversion -Wparentheses
CFLAGS += -DFOLLY_F14_FORCE_FALLBACK=1
# 编译动态库必须加：位置无关代码
CFLAGS += -fPIC

# 链接选项
LDFLAGS_SHARED = $(shell $(PKGCONF) --libs libdpdk)
LDFLAGS_STATIC = $(shell $(PKGCONF) --static --libs libdpdk)
# 动态库链接选项：-shared 生成 .so
LDFLAGS_LIB = -shared $(shell $(PKGCONF) --libs libdpdk)

# 编译动态库规则（输出到 ../ 目录，和 main 同位置）
$(OUT_DIR)/$(LIB_NAME): $(LIB_SRCS) $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(LIB_SRCS) -o $@ $(LDFLAGS_LIB)

# 动态链接可执行文件
$(OUT_DIR)/$(APP)-shared: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_SHARED)

# 静态链接可执行文件
$(OUT_DIR)/$(APP)-static: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_STATIC)

build:
	@mkdir -p $@

# 清理：同时删除动态库
clean:
	rm -f $(OUT_DIR)/$(APP) \
	      $(OUT_DIR)/$(APP)-static \
	      $(OUT_DIR)/$(APP)-shared \
	      $(OUT_DIR)/$(LIB_NAME)
	test -d build && rmdir -p build || true