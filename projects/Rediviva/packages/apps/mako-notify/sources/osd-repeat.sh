# SPDX-License-Identifier: GPL-2.0-or-later
# Hold-to-repeat for volume and brightness. Sourced by input_sense.
# One interval, no acceleration. The first step runs before this returns.
# Evdev value 2 is ignored: the kernel autorepeat rate is not used.

OSD_REPEAT_INTERVAL=0.25
OSD_REPEAT_PID="${OSD_REPEAT_PID:-}"
OSD_NOTIFY_BIN="${OSD_NOTIFY_BIN:-/usr/bin/osd-notify}"

osd_adjust() {
    local kind="$1"
    local direction="$2"
    if [ "${kind}" = "volume" ]; then
        volume "${direction}"
        return
    fi
    if declare -F osd_adjust_brightness >/dev/null 2>&1; then
        osd_adjust_brightness "${direction}"
        return
    fi
    brightness "${direction}"
}

# Detach so releasing the key does not cancel the popup send.
# The extra shell exits as soon as the notify process is running, and
# that process is reparented. The input loop does not keep a zombie
# for every step, and stop_osd_repeat does not signal the popup.
osd_notify_detached() {
    (
        if command -v setsid >/dev/null 2>&1; then
            setsid "${OSD_NOTIFY_BIN}" "$@" >/dev/null 2>&1 &
        else
            "${OSD_NOTIFY_BIN}" "$@" >/dev/null 2>&1 &
        fi
    )
}

stop_osd_repeat() {
    if [ -n "${OSD_REPEAT_PID}" ]; then
        kill "${OSD_REPEAT_PID}" 2>/dev/null || true
        wait "${OSD_REPEAT_PID}" 2>/dev/null || true
    fi
    OSD_REPEAT_PID=""
}

start_osd_repeat() {
    local kind="$1"
    local direction="$2"
    stop_osd_repeat
    osd_adjust "${kind}" "${direction}"
    osd_notify_detached "${kind}" -no-es
    (
        while true; do
            sleep "${OSD_REPEAT_INTERVAL}"
            osd_adjust "${kind}" "${direction}"
            osd_notify_detached "${kind}" -no-es
        done
    ) &
    OSD_REPEAT_PID=$!
}

# value 1 starts the timer, value 0 stops it, value 2 does nothing.
osd_on_level_event() {
    local kind="$1"
    local direction="$2"
    local value="$3"
    case "${value}" in
        1)
            start_osd_repeat "${kind}" "${direction}"
            ;;
        0)
            stop_osd_repeat
            ;;
        2)
            ;;
    esac
}
