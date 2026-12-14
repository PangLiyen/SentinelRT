QNX_ARCH ?= x86_64
OUT := ../../build/$(QNX_ARCH)
QCC ?= qcc
FLAGS := -Vgcc_nto$(QNX_ARCH) -std=c11 -Wall -Wextra -Werror -O2 -D_QNX_SOURCE -I../../common/include
UTIL := ../../common/src/ipc_util.c

all:
	@mkdir -p $(OUT)
	$(QCC) $(FLAGS) -o $(OUT)/ipc_smoke ipc_smoke.c $(UTIL)
	$(QCC) $(FLAGS) -o $(OUT)/guard_client ../actuator_guard/guard_client.c $(UTIL)
	$(QCC) $(FLAGS) -o $(OUT)/ipc_bench ipc_bench.c $(UTIL)
