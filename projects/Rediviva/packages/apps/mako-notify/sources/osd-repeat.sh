# SPDX-License-Identifier: GPL-2.0-or-later
# Hold-to-repeat for volume and brightness. Sourced by input_sense.
# One interval, no acceleration. The first step runs before this returns.
# Evdev value 2 is ignored: the kernel autorepeat rate is not used.

OSD_REPEAT_INTERVAL=0.25
OSD_REPEAT_PID="${OSD_REPEAT_PID:-}"
OSD_NOTIFY_PID="${OSD_NOTIFY_PID:-}"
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

# Reap a finished send so the next step can start one. A live send is
# left alone: the level was already stored, and stacking another notify
# behind it is what made a hold lag.
osd_notify_reap() {
    if [ -z "${OSD_NOTIFY_PID}" ]; then
        return 0
    fi
    if kill -0 "${OSD_NOTIFY_PID}" 2>/dev/null; then
        return 0
    fi
    wait "${OSD_NOTIFY_PID}" 2>/dev/null || true
    OSD_NOTIFY_PID=""
}

# Detach so releasing the key does not cancel the popup send.
# setsid is a direct child, so its pid can be tested. stop_osd_repeat
# does not signal it. A step whose previous send is still running is
# dropped instead of queued.
osd_notify_detached() {
    osd_notify_reap
    if [ -n "${OSD_NOTIFY_PID}" ]; then
        return 0
    fi
    if command -v setsid >/dev/null 2>&1; then
        setsid "${OSD_NOTIFY_BIN}" "$@" >/dev/null 2>&1 &
    else
        "${OSD_NOTIFY_BIN}" "$@" >/dev/null 2>&1 &
    fi
    OSD_NOTIFY_PID=$!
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
    osd_notify_detached "${kind}"
    (
        # input_sense and the host test may have an EXIT trap. This loop
        # must not run it when the key is released.
        trap - EXIT
        while true; do
            sleep "${OSD_REPEAT_INTERVAL}"
            osd_adjust "${kind}" "${direction}"
            osd_notify_detached "${kind}"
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
