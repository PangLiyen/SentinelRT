QNX_ARCH ?= x86_64
SERVICES := event_logger health_monitor actuator_guard safety_core ingress

all: info $(SERVICES)
	@echo "Outputs:" && ls -l build/$(QNX_ARCH)

info:
	@command -v qcc >/dev/null || { echo "error: qcc not found; source qnxsdp-env.sh" >&2; exit 1; }
	@qcc -V 2>&1 || true
	@echo "QNX_TARGET=$$QNX_TARGET  QNX_ARCH=$(QNX_ARCH)  build=release (-O2)"

$(SERVICES): info
	$(MAKE) -C $@ QNX_ARCH=$(QNX_ARCH)

# Pure logic on the host with sanitizers (no QNX SDP needed).
HOST_CC     ?= gcc
HOST_CFLAGS := -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=all
HOST_INC    := -Icommon/include -Icommon/third_party -Iactuator_guard/include -Isafety_core/include -Itests
HOST_OUT    := build/host

host-test:
	@../scripts/check_pure.sh
	@python3 ../scripts/gen_reason_codes.py --check
	@mkdir -p $(HOST_OUT)
	$(HOST_CC) $(HOST_CFLAGS) $(HOST_INC) -o $(HOST_OUT)/test_hdr \
		tests/common/test_hdr.c common/src/protocol_validation.c
	$(HOST_OUT)/test_hdr

clean:
	rm -rf build

.PHONY: all info host-test clean $(SERVICES)
