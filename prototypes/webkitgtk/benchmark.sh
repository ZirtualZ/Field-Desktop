#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
HOST_DISPLAY=${DISPLAY:?Set DISPLAY to a host X server for Xephyr}
TEST_DISPLAY=${FIELD_BENCHMARK_DISPLAY:-:119}
TEMP_DIR=$(mktemp -d)
XEPHYR_PID=
DESKTOP_PID=
WM_PID=
WEBKIT_PID=

cleanup()
{
    for pid in "$WEBKIT_PID" "$DESKTOP_PID" "$WM_PID" "$XEPHYR_PID"; do
        if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
            kill "$pid" 2>/dev/null || true
        fi
    done
    for pid in "$WEBKIT_PID" "$DESKTOP_PID" "$WM_PID" "$XEPHYR_PID"; do
        if [ -n "$pid" ]; then
            wait "$pid" 2>/dev/null || true
        fi
    done
    rm -rf -- "$TEMP_DIR"
}
trap cleanup EXIT HUP INT TERM

for tool in Xephyr xdotool xdpyinfo awk date getconf; do
    command -v "$tool" >/dev/null 2>&1 || {
        printf 'Missing benchmark tool: %s\n' "$tool" >&2
        exit 1
    }
done
for binary in "$ROOT/simple-desktop" "$ROOT/simple-wm" \
              "$ROOT/prototypes/webkitgtk/webkit-shell"; do
    if [ ! -x "$binary" ]; then
        printf 'Build required benchmark binary first: %s\n' "$binary" >&2
        exit 1
    fi
done

mkdir -p "$TEMP_DIR/home/Desktop" "$TEMP_DIR/home/.config"
DISPLAY="$HOST_DISPLAY" Xephyr "$TEST_DISPLAY" -screen 1280x800 \
    -ac -noreset -nolisten tcp > "$TEMP_DIR/xephyr.log" 2>&1 &
XEPHYR_PID=$!

ready=0
attempt=0
while [ "$attempt" -lt 60 ]; do
    if DISPLAY="$TEST_DISPLAY" xdpyinfo >/dev/null 2>&1; then
        ready=1
        break
    fi
    if ! kill -0 "$XEPHYR_PID" 2>/dev/null; then
        break
    fi
    attempt=$((attempt + 1))
    sleep 0.1
done
if [ "$ready" -ne 1 ]; then
    printf 'Xephyr did not become ready on %s\n' "$TEST_DISPLAY" >&2
    exit 1
fi

wait_for_window()
{
    title=$1
    pid=$2
    attempt=0
    while [ "$attempt" -lt 100 ]; do
        if DISPLAY="$TEST_DISPLAY" xdotool search --onlyvisible \
            --name "$title" >/dev/null 2>&1; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            printf 'Process exited before its window appeared: %s\n' "$title" >&2
            return 1
        fi
        attempt=$((attempt + 1))
        sleep 0.1
    done
    printf 'Timed out waiting for window: %s\n' "$title" >&2
    return 1
}

tree_pids()
{
    pid=$1
    [ -r "/proc/$pid/status" ] || return 0
    printf '%s\n' "$pid"
    children=$(cat "/proc/$pid/task/$pid/children" 2>/dev/null || true)
    for child in $children; do
        tree_pids "$child"
    done
}

tree_metric()
{
    metric=$1
    shift
    pids=
    for root_pid in "$@"; do
        pids="$pids $(tree_pids "$root_pid")"
    done
    printf '%s\n' "$pids" | awk 'NF && !seen[$1]++ { print $1 }' |
        while IFS= read -r pid; do
            case "$metric" in
                ticks)
                    awk '{ print $14 + $15 }' "/proc/$pid/stat" 2>/dev/null || true
                    ;;
                memory)
                    if [ -r "/proc/$pid/smaps_rollup" ]; then
                        awk '/^Pss:/ { print $2; found=1 } END { if (!found) print 0 }' \
                            "/proc/$pid/smaps_rollup"
                    else
                        awk '/^VmRSS:/ { print $2; found=1 } END { if (!found) print 0 }' \
                            "/proc/$pid/status"
                    fi
                    ;;
            esac
        done | awk '{ total += $1 } END { print total + 0 }'
}

measure_idle()
{
    label=$1
    shift
    before=$(tree_metric ticks "$@")
    sleep 5
    after=$(tree_metric ticks "$@")
    memory=$(tree_metric memory "$@")
    clock=$(getconf CLK_TCK)
    cpu=$(awk -v start="$before" -v end="$after" -v hz="$clock" \
        'BEGIN { printf "%.2f", (end - start) * 100 / hz / 5 }')
    printf '%s pss_kb=%s idle_cpu_percent_one_core=%s interval_seconds=5\n' \
        "$label" "$memory" "$cpu"
}

measure_input()
{
    label=$1
    title=$2
    key=$3
    pid=$4
    start=$(date +%s%N)
    DISPLAY="$TEST_DISPLAY" xdotool key --clearmodifiers "$key"
    wait_for_window "$title" "$pid"
    end=$(date +%s%N)
    latency_ms=$(awk -v start="$start" -v end="$end" \
        'BEGIN { printf "%.1f", (end - start) / 1000000 }')
    printf '%s launcher_open_input_ms=%s\n' "$label" "$latency_ms"
}

start=$(date +%s%N)
DISPLAY="$TEST_DISPLAY" HOME="$TEMP_DIR/home" \
XDG_CONFIG_HOME="$TEMP_DIR/home/.config" \
XDG_DATA_HOME="$TEMP_DIR/home/.local/share" \
"$ROOT/simple-desktop" --x-session > "$TEMP_DIR/gtk.log" 2>&1 &
DESKTOP_PID=$!
wait_for_window 'Field Desktop' "$DESKTOP_PID"
end=$(date +%s%N)
gtk_startup_ms=$(awk -v start="$start" -v end="$end" \
    'BEGIN { printf "%.1f", (end - start) / 1000000 }')
printf 'gtk4 startup_to_window_ms=%s\n' "$gtk_startup_ms"
measure_input gtk4 Applications alt+space "$DESKTOP_PID"
DISPLAY="$TEST_DISPLAY" xdotool key Escape
measure_idle gtk4-shell-and-wm "$DESKTOP_PID"
kill "$DESKTOP_PID" 2>/dev/null || true
wait "$DESKTOP_PID" 2>/dev/null || true
DESKTOP_PID=

DISPLAY="$TEST_DISPLAY" "$ROOT/simple-wm" > "$TEMP_DIR/wm.log" 2>&1 &
WM_PID=$!
wait_for_window 'Field Desktop taskbar' "$WM_PID"
start=$(date +%s%N)
DISPLAY="$TEST_DISPLAY" "$ROOT/prototypes/webkitgtk/webkit-shell" \
    > "$TEMP_DIR/webkit.log" 2>&1 &
WEBKIT_PID=$!
wait_for_window 'Field HTML Prototype' "$WEBKIT_PID"
end=$(date +%s%N)
webkit_startup_ms=$(awk -v start="$start" -v end="$end" \
    'BEGIN { printf "%.1f", (end - start) / 1000000 }')
printf 'webkitgtk startup_to_window_ms=%s\n' "$webkit_startup_ms"
measure_input webkitgtk 'Field HTML Prototype - Applications' slash "$WEBKIT_PID"
DISPLAY="$TEST_DISPLAY" xdotool key Escape
measure_idle webkitgtk-plus-wm "$WM_PID" "$WEBKIT_PID"