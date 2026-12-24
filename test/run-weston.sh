#!/bin/sh
set -eu

WESTON="$1"
RUNTIME_BASE="$2"
shift 2

RUNTIME_DIR="$(mktemp -d "$RUNTIME_BASE/w-XXXXXX")"
SOCKET="wl-$$"
WESTON_PID=""

cleanup() {
    if [ -n "$WESTON_PID" ]; then
        kill "$WESTON_PID" 2>/dev/null || true
        wait "$WESTON_PID" 2>/dev/null || true
    fi
    rm -rf "$RUNTIME_DIR"
}
trap cleanup EXIT INT TERM

WESTON_ARGS="--backend=headless-backend.so --no-config --idle-time=0 --socket=$SOCKET"
if "$WESTON" --help 2>/dev/null | grep -q -- "--fake-seat"; then
    WESTON_ARGS="$WESTON_ARGS --fake-seat"
fi

WESTON_LOG="$RUNTIME_DIR/weston.log"
XDG_RUNTIME_DIR="$RUNTIME_DIR" "$WESTON" $WESTON_ARGS >"$WESTON_LOG" 2>&1 &
WESTON_PID=$!

i=0
while [ ! -S "$RUNTIME_DIR/$SOCKET" ] && [ "$i" -lt 300 ]; do
    if ! kill -0 "$WESTON_PID" 2>/dev/null; then
        break
    fi
    sleep 0.01
    i=$((i + 1))
done

if [ ! -S "$RUNTIME_DIR/$SOCKET" ]; then
    echo "Failed to start weston headless compositor" >&2
    cat "$WESTON_LOG" >&2
    exit 1
fi

export WAYLAND_DISPLAY="$RUNTIME_DIR/$SOCKET"
export GDK_BACKEND=wayland
export GSK_RENDERER=cairo
export GTK_A11Y=none

"$@"
