# SPDX-License-Identifier: BSD-3-Clause
# Copyright(c) 2010-2014 Intel Corporation
CXX = g++
APP = main
LIB_NAME = libdpdk.so
OUT_DIR = ..

SRCS-y :=  utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp posix/epoll.cpp infra/ringbuffer.cpp
LIB_SRCS := utils.cpp interface.cpp infra/timer.cpp posix/socket.cpp posix/epoll.cpp infra/ringbuffer.cpp

DEPEND :=  dpdkburst.hpp protocol.hpp infra/mempool.hpp utils.hpp interface.hpp \
infra/timer.hpp posix/socket.hpp posix/fd.hpp infra/ringbuffer.hpp server.hpp \
protocol/tcp.hpp posix/epoll.hpp infra/SafeUnorderedSet.hpp infra/SafeMap.hpp interface.h \
infra/ringbuffer.cpp

PKGCONF ?= pkg-config

ifneq ($(shell $(PKGCONF) --exists libdpdk && echo 0),0)
$(error "no installation of DPDK found")
endif

all: lib
.PHONY: shared static lib clean

lib: $(OUT_DIR)/$(LIB_NAME)

PC_FILE := $(shell $(PKGCONF) --path libdpdk 2>/dev/null)

# 编译选项
CFLAGS += -O0 -g $(shell $(PKGCONF) --cflags libdpdk) -std=c++23
CFLAGS += -fno-omit-frame-pointer
CFLAGS += -DALLOW_EXPERIMENTAL_API -Wall -Wextra -Werror -Wconversion -Wparentheses
CFLAGS += -DFOLLY_F14_FORCE_FALLBACK=1
CFLAGS += -fPIC

#需要将dpdk库作为静态库，然后生成动态库，这样使用dlopen以及DEEPBIND才不会加载到全局符号
LDFLAGS_LIB = -shared \
-Wl,--whole-archive \
$(shell $(PKGCONF) --static --libs libdpdk | sed 's/-lsystemd//g') \
-Wl,--no-whole-archive  \
-pthread -ldl -lrt -lm -lz

$(OUT_DIR)/$(LIB_NAME): $(LIB_SRCS) $(DEPEND) Makefile $(PC_FILE) | build
	$(CXX) $(CFLAGS) $(LIB_SRCS) -o $@ $(LDFLAGS_LIB)

build:
	@mkdir -p $@

clean:
	rm -f $(OUT_DIR)/$(APP) \
	      $(OUT_DIR)/$(APP)-static \
	      $(OUT_DIR)/$(APP)-shared \
	      $(OUT_DIR)/$(LIB_NAME)
	test -d build && rmdir -p build || true
