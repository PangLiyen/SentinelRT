# Shared rules for QNX service Makefiles. Source qnxsdp-env.sh first.
QNX_ARCH ?= x86_64
QCC      ?= qcc
QCCFLAGS := -Vgcc_nto$(QNX_ARCH)
CFLAGS   := -std=c11 -Wall -Wextra -Werror -O2
CPPFLAGS := -D_QNX_SOURCE -I../common/include -I../common/third_party -Iinclude
LDLIBS   ?=

OUT  := ../build/$(QNX_ARCH)
SRCS := $(wildcard src/*.c) $(wildcard ../common/src/*.c)
HDRS := $(wildcard include/*.h) $(wildcard ../common/include/sentinel/*.h)

all: $(OUT)/$(NAME)

$(OUT)/$(NAME): $(SRCS) $(HDRS)
	@mkdir -p $(OUT)
	$(QCC) $(QCCFLAGS) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

clean:
	rm -f $(OUT)/$(NAME)

.PHONY: all clean
