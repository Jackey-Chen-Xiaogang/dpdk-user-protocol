# SPDX-License-Identifier: BSD-3-Clause
# Copyright(c) 2010-2014 Intel Corporation
CXX = g++
# binary name
APP = main

# 1. 定义输出目录为父目录
OUT_DIR = ..

# all source are stored in SRCS-y
SRCS-y := main.cpp utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp coro.cpp 
DEPEND := main.cpp dpdkburst.hpp protocol.hpp infra/mempool.hpp utils.hpp interface.hpp \
 infra/timer.hpp posix/socket.hpp posix/fd.hpp infra/ringbuffer.hpp server.hpp main.cpp utils.cpp interface.cpp \
 protocol/tcp.hpp infra/timer.cpp posix/socket.cpp coro.cpp coro.hpp infra/SafeUnorderedSet.hpp posix/sch.hpp 

PKGCONF ?= pkg-config

# Build using pkg-config variables if possible
ifneq ($(shell $(PKGCONF) --exists libdpdk && echo 0),0)
$(error "no installation of DPDK found")
endif

all: shared
.PHONY: shared static

# 2. 修改链接规则，指向父目录
shared: $(OUT_DIR)/$(APP)-shared
	ln -sf $(APP)-shared $(OUT_DIR)/$(APP)
static: $(OUT_DIR)/$(APP)-static
	ln -sf $(APP)-static $(OUT_DIR)/$(APP)

PC_FILE := $(shell $(PKGCONF) --path libdpdk 2>/dev/null)
CFLAGS += -O0 -g $(shell $(PKGCONF) --cflags libdpdk)  -std=c++23
LDFLAGS_SHARED = $(shell $(PKGCONF) --libs libdpdk)
LDFLAGS_STATIC = $(shell $(PKGCONF) --static --libs libdpdk)

CFLAGS += -DALLOW_EXPERIMENTAL_API -Wall -Wextra -Werror -Wconversion -Wparentheses

# 3. 修改编译目标，输出到父目录
# 注意：这里依赖项依然是本地的 Makefile 和 main.cpp
$(OUT_DIR)/$(APP)-shared: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_SHARED)

$(OUT_DIR)/$(APP)-static: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_STATIC)

build:
	@mkdir -p $@

.PHONY: clean
# 4. 修改清理规则，删除父目录下的文件
clean:
	rm -f $(OUT_DIR)/$(APP) $(OUT_DIR)/$(APP)-static $(OUT_DIR)/$(APP)-shared
	test -d build && rmdir -p build || true