#!/bin/sh
# Runs ON THE QNX TARGET. Usage: run_qnx_services.sh [start|stop|restart|status]
DIR=${SENTINEL_DIR:-/tmp/sentinel}
CFG=$DIR/safety_policy.json
PIDS=$DIR/pids

# Startup order (spec 3.2) and priorities (spec 3).
SERVICES="event_logger:logger:10 health_monitor:health:30 actuator_guard:guard:40 safety_core:core:35 ingress:-:20"

running() { pidin -f N 2>/dev/null | grep -q "$1"; }

stop() {
    for name in ingress safety_core actuator_guard health_monitor event_logger; do
        slay -f "sentinel_$name" >/dev/null 2>&1
    done
    echo "stopped"
}

start() {
    [ -f "$CFG" ] || { echo "error: missing $CFG" >&2; exit 1; }
    : > "$PIDS"
    for entry in $SERVICES; do
        name=${entry%%:*}; rest=${entry#*:}; reg=${rest%%:*}; prio=${rest#*:}
        bin=$DIR/sentinel_$name
        [ -x "$bin" ] || { echo "error: missing $bin" >&2; stop; exit 1; }
        on -p "$prio" "$bin" "$CFG" > "$DIR/$name.log" 2>&1 &
        echo "sentinel_$name $!" >> "$PIDS"
        if [ "$reg" != "-" ]; then
            i=0
            while [ ! -e "/dev/name/local/sentinel/$reg" ]; do
                i=$((i + 1))
                [ "$i" -le 50 ] || { echo "error: $name did not register" >&2; cat "$DIR/$name.log" >&2; stop; exit 1; }
                sleep 0.1
            done
        else
            sleep 1
            running "sentinel_$name" || { echo "error: $name exited" >&2; cat "$DIR/$name.log" >&2; stop; exit 1; }
        fi
        echo "started sentinel_$name (prio $prio)"
    done
}

case "${1:-start}" in
    start) start ;;
    stop) stop ;;
    restart) stop; sleep 1; start ;;
    status) pidin -f aNp 2>/dev/null | grep sentinel_ || { echo "nothing running"; exit 1; } ;;
    *) echo "usage: $0 [start|stop|restart|status]" >&2; exit 2 ;;
esac
