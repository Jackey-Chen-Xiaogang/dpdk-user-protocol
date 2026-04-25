# SPDX-License-Identifier: BSD-3-Clause
# Copyright(c) 2010-2014 Intel Corporation
CXX = g++
APP = main
OUT_DIR = ..

SRCS-y := main.cpp utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp coro.cpp
DEPEND := main.cpp dpdkburst.hpp protocol.hpp infra/mempool.hpp utils.hpp interface.hpp \
 infra/timer.hpp posix/socket.hpp posix/fd.hpp infra/ringbuffer.hpp server.hpp main.cpp utils.cpp interface.cpp \
 protocol/tcp.hpp infra/timer.cpp posix/socket.cpp coro.cpp coro.hpp infra/SafeUnorderedSet.hpp posix/sch.hpp infra/SafeMap.hpp

PKGCONF ?= pkg-config

ifneq ($(shell $(PKGCONF) --exists libdpdk && echo 0),0)
$(error "no installation of DPDK found")
endif

all: shared
.PHONY: shared static

shared: $(OUT_DIR)/$(APP)-shared
	ln -sf $(APP)-shared $(OUT_DIR)/$(APP)
static: $(OUT_DIR)/$(APP)-static
	ln -sf $(APP)-static $(OUT_DIR)/$(APP)

# ... 前面保持不变 ...

PC_FILE := $(shell $(PKGCONF) --path libdpdk 2>/dev/null)

# 修复核心：添加 FOLLY_F14_FORCE_FALLBACK 宏
# 同时建议添加 -fno-stack-protector (有时DPDK与Folly共存时有干扰)
CFLAGS += -O0 -g $(shell $(PKGCONF) --cflags libdpdk) -std=c++23
CFLAGS += -DALLOW_EXPERIMENTAL_API -Wall -Wextra -Werror -Wconversion -Wparentheses
CFLAGS += -DFOLLY_F14_FORCE_FALLBACK=1

FOLLY_LIBS = \
  -lfolly \
  -lfmt \
  -lgflags \
  -lglog \
  -ldouble-conversion \
  -levent \
  -lboost_context \
  -ldl \
  -pthread \
  -lz \
  -llz4 \
  -lzstd \
  -liberty \
  -lsnappy \
  -luring

# 确保链接顺序：源文件在先，库文件在后
LDFLAGS_SHARED = $(shell $(PKGCONF) --libs libdpdk) $(FOLLY_LIBS)
LDFLAGS_STATIC = $(shell $(PKGCONF) --static --libs libdpdk) $(FOLLY_LIBS)

$(OUT_DIR)/$(APP)-shared: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_SHARED)

# ... 后面保持不变 ...

$(OUT_DIR)/$(APP)-static: $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(SRCS-y) -o $@ $(LDFLAGS_STATIC)

build:
	@mkdir -p $@

.PHONY: clean
clean:
	rm -f $(OUT_DIR)/$(APP) $(OUT_DIR)/$(APP)-static $(OUT_DIR)/$(APP)-shared
	test -d build && rmdir -p build || true
