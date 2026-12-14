#!/bin/sh
# Fail if a pure-logic file (FD-06) includes a QNX header.
set -eu
cd "$(dirname "$0")/.."

PURE="
qnx/common/include/sentinel/units.h
qnx/common/include/sentinel/ipc_types.h
qnx/common/include/sentinel/message_types.h
qnx/common/include/sentinel/reason_codes.h
qnx/common/include/sentinel/protocol_validation.h
qnx/common/src/protocol_validation.c
qnx/common/src/ring.c
qnx/common/src/config.c
qnx/actuator_guard/src/authorization_check.c
qnx/actuator_guard/src/lease_monitor.c
qnx/actuator_guard/src/output_model.c
qnx/safety_core/src/state_machine.c
qnx/safety_core/src/sequence_guard.c
qnx/safety_core/src/command_validator.c
qnx/safety_core/src/braking_model.c
qnx/safety_core/src/authorization.c
qnx/safety_core/src/core_engine.c
qnx/safety_core/src/decision_events.c
qnx/common/include/sentinel/config.h
qnx/common/include/sentinel/ring.h
qnx/common/include/sentinel/event.h
qnx/ingress/src/wire_parser.c
qnx/ingress/src/wire_encoder.c
qnx/ingress/src/framing.c
qnx/ingress/include/ingress.h
qnx/common/src/event_json.c
qnx/health_monitor/src/fault_classifier.c
qnx/health_monitor/src/heartbeat_tracker.c
qnx/event_logger/src/event_queue.c
"

status=0
for f in $PURE; do
    if [ ! -f "$f" ]; then
        echo "error: missing pure file $f" >&2; status=1
    elif grep -nE '#include[[:space:]]*<sys/(neutrino|dispatch)\.h>|sentinel/pulse_codes\.h' "$f"; then
        echo "error: QNX header in pure file $f" >&2; status=1
    fi
done
[ "$status" -eq 0 ] && echo "check_pure: ok"
exit "$status"
