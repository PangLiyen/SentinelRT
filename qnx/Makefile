QNX_ARCH ?= x86_64
SERVICES := event_logger health_monitor actuator_guard safety_core ingress

all: info $(SERVICES) test-tools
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
HOST_INC    := -Icommon/include -Icommon/third_party -Iactuator_guard/include -Isafety_core/include \
	-Iingress/include -Ihealth_monitor/include -Ievent_logger/include -Itests
HOST_OUT    := build/host
GUARD_PURE  := actuator_guard/src/authorization_check.c actuator_guard/src/lease_monitor.c \
	actuator_guard/src/output_model.c

TESTS := test_hdr test_ring test_config test_guard test_logic test_engine test_wire test_services
test_hdr_SRC    := tests/common/test_hdr.c common/src/protocol_validation.c
test_ring_SRC   := tests/common/test_ring.c common/src/ring.c
test_config_SRC := tests/common/test_config.c common/src/config.c
test_guard_SRC   = tests/actuator_guard/test_guard.c $(GUARD_PURE)

CORE_PURE   := safety_core/src/authorization.c safety_core/src/braking_model.c safety_core/src/sequence_guard.c \
	safety_core/src/state_machine.c safety_core/src/command_validator.c safety_core/src/core_engine.c \
	safety_core/src/decision_events.c
test_logic_SRC   = tests/safety_core/test_logic.c $(CORE_PURE)
test_engine_SRC  = tests/safety_core/test_engine.c $(CORE_PURE)

test_wire_SRC    = tests/ingress/test_wire.c ingress/src/wire_parser.c ingress/src/wire_encoder.c ingress/src/framing.c

test_services_SRC = tests/common/test_services.c health_monitor/src/heartbeat_tracker.c \
	health_monitor/src/fault_classifier.c event_logger/src/event_queue.c common/src/event_json.c

host-test: $(addprefix $(HOST_OUT)/,$(TESTS))
	@../scripts/check_pure.sh
	@python3 ../scripts/gen_reason_codes.py --check
	@for t in $(TESTS); do echo "== $$t"; $(HOST_OUT)/$$t || exit 1; done

.SECONDEXPANSION:
$(HOST_OUT)/test_%: $$(test_$$*_SRC) FORCE
	@mkdir -p $(HOST_OUT)
	$(HOST_CC) $(HOST_CFLAGS) -D_DEFAULT_SOURCE $(HOST_INC) -o $@ $(test_$*_SRC)

# All services built against the host test shim (tests/shim). NOT a QNX build.
SHIM_OUT    := build/shim
SHIM_CFLAGS := $(HOST_CFLAGS) -D_GNU_SOURCE -Itests/shim $(HOST_INC) -pthread
SHIM_LIB    := tests/shim/qnx_shim.c

shim:
	@mkdir -p $(SHIM_OUT)
	@for s in $(SERVICES); do echo "shim: sentinel_$$s"; \
		$(HOST_CC) $(SHIM_CFLAGS) -I$$s/include -o $(SHIM_OUT)/sentinel_$$s $$s/src/*.c common/src/*.c $(SHIM_LIB) || exit 1; done
	$(HOST_CC) $(SHIM_CFLAGS) -o $(SHIM_OUT)/ipc_smoke tests/ipc_smoke/ipc_smoke.c common/src/ipc_util.c $(SHIM_LIB)
	$(HOST_CC) $(SHIM_CFLAGS) -o $(SHIM_OUT)/guard_client tests/actuator_guard/guard_client.c common/src/ipc_util.c $(SHIM_LIB)

	$(HOST_CC) $(SHIM_CFLAGS) -o $(SHIM_OUT)/ipc_bench tests/ipc_smoke/ipc_bench.c common/src/ipc_util.c $(SHIM_LIB)

FUZZ_N ?= 2000000
fuzz:
	@mkdir -p $(HOST_OUT)
	$(HOST_CC) $(HOST_CFLAGS) -DFUZZ_STANDALONE $(HOST_INC) -o $(HOST_OUT)/fuzz_wire \
		tests/ingress/fuzz_wire.c ingress/src/wire_parser.c ingress/src/framing.c
	$(HOST_OUT)/fuzz_wire $(FUZZ_N)

test-tools: info
	$(MAKE) -C tests/ipc_smoke QNX_ARCH=$(QNX_ARCH)

clean:
	rm -rf build

FORCE:
.PHONY: all info fuzz host-test shim test-tools clean FORCE $(SERVICES)
