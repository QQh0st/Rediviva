#!/bin/bash
# Host check for handle-hdmi-hotplug PipeWire routing. No firmware image
# is built. pactl, wlr-randr, amixer, and killall are mocked.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO_ROOT="$(cd "${ROOT}/../../../.." && pwd)"
SCRIPT="${ROOT}/sources/scripts/handle-hdmi-hotplug"
AUDIO_BOOT="${ROOT}/autostart/050-audio"
SWAY_INIT="${REPO_ROOT}/projects/Rediviva/packages/wayland/compositor/sway/autostart/111-sway-init"
SYSTEM_UTILS_MK="${REPO_ROOT}/projects/Rediviva/packages/sysutils/system-utils/package.mk"
OUTPUT_MONITOR="${REPO_ROOT}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/output_monitor"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
	echo "FAIL: $*" >&2
	exit 1
}

assert_eq() {
	local got="$1"
	local want="$2"
	local label="$3"
	if [ "${got}" != "${want}" ]; then
		fail "${label}: got [${got}] want [${want}]"
	fi
}

assert_contains() {
	local file="$1"
	local needle="$2"
	local label="$3"
	grep -F -q -- "${needle}" "${file}" || fail "${label}: missing [${needle}] in ${file}"
}

assert_not_contains() {
	local file="$1"
	local needle="$2"
	local label="$3"
	if grep -F -q -- "${needle}" "${file}"; then
		fail "${label}: unexpected [${needle}] in ${file}"
	fi
}

sh -n "${SCRIPT}"
sh -n "${AUDIO_BOOT}"
bash -n "${SWAY_INIT}"

MOCK="${WORK}/bin"
mkdir -p "${MOCK}" "${WORK}/state" "${WORK}/runtime"

HDMI_SINK="alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback"
INTERNAL_SINK="alsa_output._sys_devices_platform_soc_5096000.codec_sound_card0.stereo-fallback"

# Shared mock state. Each case resets these files.
reset_state() {
	rm -rf "${WORK}/state"
	mkdir -p "${WORK}/state"
	: > "${WORK}/pactl.log"
	: > "${WORK}/wlr-randr.log"
	: > "${WORK}/killall.log"
	: > "${WORK}/amixer.log"
	: > "${WORK}/state/set-setting.log"
	echo "connected" > "${WORK}/hdmi-status.last"
	echo "alsa_output.internal" > "${WORK}/state/default-sink"
	echo "1" > "${WORK}/state/hdmi-sink-present"
	echo "1" > "${WORK}/state/hdmi-card-present"
	echo "off" > "${WORK}/state/hdmi-profile"
	echo "0" > "${WORK}/state/pactl-fail"
	echo "42" > "${WORK}/state/audio.volume"
	echo "1" > "${WORK}/state/wayland-ready"
	echo "1" > "${WORK}/state/h616-controls"
	printf '12\n34\n' > "${WORK}/state/sink-inputs"
	rm -f "${WORK}/runtime/wayland-1"
	if [ "$(cat "${WORK}/state/wayland-ready")" = "1" ]; then
		python3 -c 'import socket,sys; s=socket.socket(socket.AF_UNIX); s.bind(sys.argv[1]); s.close()' \
			"${WORK}/runtime/wayland-1"
	fi
}

cat > "${WORK}/functions.sh" << 'EOF'
# Mock get_setting / set_setting for the host test. The real helpers
# live in 001-functions and read system.cfg.
get_setting() {
	if [ "${1:-}" = "audio.volume" ] && [ -f "${HDMI_TEST_STATE}/audio.volume" ]; then
		cat "${HDMI_TEST_STATE}/audio.volume"
	fi
}

set_setting() {
	printf '%s=%s\n' "${1:-}" "${2:-}" >> "${HDMI_TEST_STATE}/set-setting.log"
	if [ "${1:-}" = "audio.volume" ]; then
		printf '%s\n' "${2:-}" > "${HDMI_TEST_STATE}/audio.volume"
	fi
}
EOF

cat > "${MOCK}/pactl" << 'EOF'
#!/bin/bash
set -euo pipefail
STATE="${HDMI_TEST_STATE}"
LOG="${HDMI_TEST_PACTL_LOG}"
printf '%s\n' "$*" >> "${LOG}"

if [ "$(cat "${STATE}/pactl-fail")" = "1" ]; then
	exit 1
fi

cmd="${1:-}"
shift || true

case "${cmd}" in
	info)
		exit 0
		;;
	get-default-sink)
		cat "${STATE}/default-sink"
		;;
	set-default-sink)
		printf '%s\n' "$1" > "${STATE}/default-sink"
		;;
	set-card-profile)
		echo "$2" > "${STATE}/hdmi-profile"
		echo "1" > "${STATE}/hdmi-sink-present"
		;;
	move-sink-input)
		printf '%s -> %s\n' "$1" "$2" >> "${STATE}/moved-inputs"
		;;
	set-sink-mute)
		printf '%s mute=%s\n' "$1" "$2" >> "${STATE}/sink-mute"
		;;
	set-sink-volume)
		printf '%s volume=%s\n' "$1" "$2" >> "${STATE}/sink-volume"
		;;
	list)
		what="${1:-}"
		short="${2:-}"
		if [ "${what}" = "short" ] && [ "${short}" = "sinks" ]; then
			echo "0	alsa_output._sys_devices_platform_soc_5096000.codec_sound_card0.stereo-fallback	PipeWire	s16le 2ch 48000Hz	SUSPENDED"
			if [ "$(cat "${STATE}/hdmi-sink-present")" = "1" ]; then
				echo "1	alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback	PipeWire	s16le 2ch 48000Hz	SUSPENDED"
			fi
			if [ -f "${STATE}/bluez-sink" ]; then
				echo "2	bluez_output.00_11_22_33_44_55.1	PipeWire	s16le 2ch 48000Hz	RUNNING"
			fi
			exit 0
		fi
		if [ "${what}" = "short" ] && [ "${short}" = "cards" ]; then
			echo "0	alsa_card._sys_devices_platform_soc_5096000.codec_sound_card0	alsa"
			if [ "$(cat "${STATE}/hdmi-card-present")" = "1" ]; then
				echo "1	alsa_card._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1	alsa"
			fi
			exit 0
		fi
		if [ "${what}" = "short" ] && [ "${short}" = "sink-inputs" ]; then
			while read -r idx; do
				[ -n "${idx}" ] || continue
				echo "${idx}	0	10	PipeWire	s16le 2ch 48000Hz"
			done < "${STATE}/sink-inputs"
			exit 0
		fi
		if [ "${what}" = "cards" ]; then
			echo "Card #0"
			echo "	Name: alsa_card._sys_devices_platform_soc_5096000.codec_sound_card0"
			echo "	Active Profile: output:stereo-fallback"
			if [ "$(cat "${STATE}/hdmi-card-present")" = "1" ]; then
				echo "Card #1"
				echo "	Name: alsa_card._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1"
				echo "	Active Profile: $(cat "${STATE}/hdmi-profile")"
				echo "	Profiles:"
				echo "		off: Off (sinks: 0, sources: 0, priority: 0, available: yes)"
				echo "		output:hdmi-stereo: HDMI Stereo (sinks: 1, sources: 0, priority: 1, available: yes)"
			fi
			exit 0
		fi
		echo "unexpected pactl list $*" >&2
		exit 1
		;;
	*)
		echo "unexpected pactl ${cmd} $*" >&2
		exit 1
		;;
esac
EOF

cat > "${MOCK}/wlr-randr" << 'EOF'
#!/bin/bash
set -euo pipefail
printf '%s\n' "$*" >> "${HDMI_TEST_WLR_LOG}"
if [ "$#" -eq 0 ]; then
	echo "HDMI-A-1 \"HDMI\""
	echo "DSI-1 \"Panel\""
fi
EOF

cat > "${MOCK}/amixer" << 'EOF'
#!/bin/bash
set -euo pipefail
STATE="${HDMI_TEST_STATE}"
LOG="${HDMI_TEST_AMIXER_LOG}"
printf '%s\n' "$*" >> "${LOG}"

card=""
cmd=""
control=""
while [ "$#" -gt 0 ]; do
	case "$1" in
		-c)
			card="$2"
			shift 2
			;;
		-q)
			shift
			;;
		sget|sset)
			cmd="$1"
			control="${2:-}"
			shift 2
			;;
		*)
			shift
			;;
	esac
done

if [ "${cmd}" = "sget" ]; then
	if [ "$(cat "${STATE}/h616-controls")" = "1" ]; then
		case "${control}" in
			"Line Out"|"DAC")
				exit 0
				;;
		esac
	fi
	if [ "${control}" = "Master" ] && [ "$(cat "${STATE}/h616-controls")" != "1" ]; then
		exit 0
	fi
	exit 1
fi

if [ "${cmd}" = "sset" ]; then
	exit 0
fi

exit 1
EOF

cat > "${MOCK}/killall" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "${HDMI_TEST_KILLALL_LOG}"
exit 0
EOF

chmod 0755 "${MOCK}/pactl" "${MOCK}/wlr-randr" "${MOCK}/amixer" "${MOCK}/killall"
mkdir -p "${WORK}/runtime"

run_hotplug() {
	PATH="${MOCK}:${PATH}" \
	HDMI_STATUS_FILE="${WORK}/hdmi-status.last" \
	HDMI_FUNCTIONS_FILE="${WORK}/functions.sh" \
	HDMI_TEST_STATE="${WORK}/state" \
	HDMI_TEST_PACTL_LOG="${WORK}/pactl.log" \
	HDMI_TEST_WLR_LOG="${WORK}/wlr-randr.log" \
	HDMI_TEST_KILLALL_LOG="${WORK}/killall.log" \
	HDMI_TEST_AMIXER_LOG="${WORK}/amixer.log" \
	XDG_RUNTIME_DIR="${WORK}/runtime" \
	WAYLAND_DISPLAY="wayland-1" \
	ALSA_PRIMARY_CARD=0 \
	PACTL_TIMEOUT=2 \
	sh "${SCRIPT}"
}

# HDMI connect switches to the HDMI sink and moves existing inputs.
reset_state
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${HDMI_SINK}" \
	"HDMI connect selects the HDMI sink"
assert_contains "${WORK}/state/moved-inputs" "12 -> ${HDMI_SINK}" \
	"HDMI connect moves sink-input 12"
assert_contains "${WORK}/state/moved-inputs" "34 -> ${HDMI_SINK}" \
	"HDMI connect moves sink-input 34"
assert_contains "${WORK}/wlr-randr.log" "--output HDMI-A-1 --preferred --on" \
	"HDMI connect still switches the HDMI output on"
assert_contains "${WORK}/pactl.log" "set-sink-mute ${HDMI_SINK} 0" \
	"HDMI connect unmutes the HDMI sink"
assert_contains "${WORK}/pactl.log" "set-sink-volume ${HDMI_SINK} 100%" \
	"HDMI connect sets the HDMI sink to 100%"
assert_eq "$(cat "${WORK}/state/audio.volume")" "42" \
	"HDMI connect does not overwrite audio.volume"
assert_eq "$(cat "${WORK}/state/set-setting.log")" "" \
	"HDMI connect does not write audio.volume"

# HDMI card present with profile off: activate a playback profile first.
reset_state
echo "0" > "${WORK}/state/hdmi-sink-present"
echo "off" > "${WORK}/state/hdmi-profile"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_contains "${WORK}/pactl.log" "set-card-profile alsa_card._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1 output:hdmi-stereo" \
	"HDMI connect activates the HDMI card profile"
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${HDMI_SINK}" \
	"HDMI connect uses the sink created by the profile change"
assert_contains "${WORK}/pactl.log" "set-sink-volume ${HDMI_SINK} 100%" \
	"HDMI connect sets 100% after the profile creates the sink"

# HDMI disconnect restores the internal H616 codec sink and saved volume.
reset_state
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${INTERNAL_SINK}" \
	"HDMI disconnect restores the H616 codec sink"
assert_contains "${WORK}/state/moved-inputs" "12 -> ${INTERNAL_SINK}" \
	"HDMI disconnect moves sink-input 12 back"
assert_contains "${WORK}/wlr-randr.log" "--output DSI-1 --preferred --on" \
	"HDMI disconnect still restores the panel output"
assert_contains "${WORK}/pactl.log" "set-sink-mute ${INTERNAL_SINK} 0" \
	"HDMI disconnect unmutes the internal speaker sink"
assert_contains "${WORK}/pactl.log" "set-sink-volume ${INTERNAL_SINK} 42%" \
	"HDMI disconnect restores the saved audio.volume"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset Line Out 100% unmute" \
	"HDMI disconnect raises Line Out to 100% unmute"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset DAC 100% unmute" \
	"HDMI disconnect raises DAC to 100% unmute"
assert_not_contains "${WORK}/amixer.log" "Speaker" \
	"HDMI disconnect does not force the Speaker control"

# Unset audio.volume falls back to 60 on the internal speaker.
reset_state
rm -f "${WORK}/state/audio.volume"
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_contains "${WORK}/pactl.log" "set-sink-volume ${INTERNAL_SINK} 60%" \
	"HDMI disconnect defaults unset audio.volume to 60"

# Invalid audio.volume also falls back to 60.
reset_state
echo "loud" > "${WORK}/state/audio.volume"
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_contains "${WORK}/pactl.log" "set-sink-volume ${INTERNAL_SINK} 60%" \
	"HDMI disconnect defaults invalid audio.volume to 60"

# An active Bluetooth default sink is left alone on plug and unplug.
reset_state
echo "bluez_output.00_11_22_33_44_55.1" > "${WORK}/state/default-sink"
touch "${WORK}/state/bluez-sink"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"bluez_output.00_11_22_33_44_55.1" \
	"HDMI connect keeps the Bluetooth default sink"
assert_not_contains "${WORK}/pactl.log" "set-default-sink" \
	"HDMI connect does not change the default sink while Bluetooth owns it"
assert_not_contains "${WORK}/pactl.log" "set-sink-mute" \
	"HDMI connect does not mute or unmute while Bluetooth owns the default sink"
assert_not_contains "${WORK}/pactl.log" "set-sink-volume" \
	"HDMI connect does not change volume while Bluetooth owns the default sink"
assert_contains "${WORK}/wlr-randr.log" "--output HDMI-A-1 --preferred --on" \
	"HDMI connect still switches video while Bluetooth owns audio"

reset_state
echo "bluez_output.00_11_22_33_44_55.1" > "${WORK}/state/default-sink"
touch "${WORK}/state/bluez-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"bluez_output.00_11_22_33_44_55.1" \
	"HDMI disconnect keeps the Bluetooth default sink"
assert_not_contains "${WORK}/pactl.log" "set-default-sink" \
	"HDMI disconnect does not change the default sink while Bluetooth owns it"
assert_not_contains "${WORK}/pactl.log" "set-sink-mute" \
	"HDMI disconnect does not mute or unmute while Bluetooth owns the default sink"
assert_not_contains "${WORK}/pactl.log" "set-sink-volume" \
	"HDMI disconnect does not change volume while Bluetooth owns the default sink"

# Missing HDMI sink: leave the default alone and still switch video.
reset_state
echo "0" > "${WORK}/state/hdmi-sink-present"
echo "0" > "${WORK}/state/hdmi-card-present"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"alsa_output.internal" \
	"missing HDMI sink leaves the default sink unchanged"
assert_contains "${WORK}/wlr-randr.log" "--output HDMI-A-1 --preferred --on" \
	"missing HDMI sink still switches the HDMI output on"
assert_not_contains "${WORK}/pactl.log" "set-sink-volume" \
	"missing HDMI sink does not change any sink volume"

# pactl timeout or failure must not break video switching.
reset_state
echo "1" > "${WORK}/state/pactl-fail"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"alsa_output.internal" \
	"pactl failure leaves the default sink unchanged"
assert_contains "${WORK}/wlr-randr.log" "--output HDMI-A-1 --preferred --on" \
	"pactl failure still switches the HDMI output on"

# Boot audio must apply the saved speaker volume before HDMI routing.
volume_line=$(grep -n '^/usr/bin/volume ' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
hotplug_line=$(grep -n '^/usr/bin/handle-hdmi-hotplug' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
master_line=$(grep -n 'amixer -c ${ALSA_PRIMARY_CARD:-0} -q sset "Master" 100%' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
lineout_line=$(grep -n 'sset "Line Out" 100% unmute' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
dac_line=$(grep -n 'sset "DAC" 100% unmute' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
sense_line=$(grep -n '^/usr/bin/hdmi_sense' "${AUDIO_BOOT}" | head -n 1 | cut -d: -f1)
[ -n "${volume_line}" ] || fail "050-audio is missing /usr/bin/volume"
[ -n "${hotplug_line}" ] || fail "050-audio is missing /usr/bin/handle-hdmi-hotplug"
[ -n "${master_line}" ] || fail "050-audio is missing the Master 100% amixer call"
[ -n "${lineout_line}" ] || fail "050-audio is missing the Line Out 100% unmute call"
[ -n "${dac_line}" ] || fail "050-audio is missing the DAC 100% unmute call"
[ -n "${sense_line}" ] || fail "050-audio is missing /usr/bin/hdmi_sense"
if [ "${volume_line}" -ge "${hotplug_line}" ]; then
	fail "050-audio must invoke /usr/bin/volume before /usr/bin/handle-hdmi-hotplug"
fi
if [ "${master_line}" -ge "${sense_line}" ]; then
	fail "050-audio must set Master 100% before /usr/bin/hdmi_sense"
fi
if [ "${lineout_line}" -ge "${sense_line}" ] || [ "${dac_line}" -ge "${sense_line}" ]; then
	fail "050-audio must raise Line Out and DAC before /usr/bin/hdmi_sense"
fi
if [ "${volume_line}" -ge "${sense_line}" ]; then
	fail "050-audio must invoke /usr/bin/volume before /usr/bin/hdmi_sense"
fi
assert_not_contains "${AUDIO_BOOT}" "sset \"Speaker\"" \
	"050-audio must not force the Speaker control"

# Rediviva owns HDMI display and audio hotplug. The old output_monitor
# script looked for a PipeWire profile named HDMI on the internal codec
# and restarted wireplumber when that profile was missing.
[ -f "${SWAY_INIT}" ] || fail "missing 111-sway-init"
[ -f "${SYSTEM_UTILS_MK}" ] || fail "missing system-utils package.mk"
assert_not_contains "${SWAY_INIT}" "output_monitor" \
	"111-sway-init must not launch output_monitor"
assert_not_contains "${SYSTEM_UTILS_MK}" "output_monitor" \
	"system-utils package.mk must not install output_monitor"
if [ -e "${OUTPUT_MONITOR}" ]; then
	fail "system-utils still ships output_monitor"
fi

# Display switching follows the Wayland socket, not pgrep.
assert_not_contains "${SCRIPT}" "pgrep -x onion-launcher" \
	"handle-hdmi-hotplug must not gate display switching on onion-launcher"
assert_not_contains "${SCRIPT}" "pgrep -x sway" \
	"handle-hdmi-hotplug must not gate display switching on pgrep sway"
assert_contains "${SCRIPT}" "WAYLAND_DISPLAY" \
	"handle-hdmi-hotplug must gate display switching on the Wayland socket"

# Wayland socket present: unplug restores DSI-1.
reset_state
echo "1" > "${WORK}/state/wayland-ready"
rm -f "${WORK}/runtime/wayland-1"
python3 -c 'import socket,sys; s=socket.socket(socket.AF_UNIX); s.bind(sys.argv[1]); s.close()' \
	"${WORK}/runtime/wayland-1"
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_contains "${WORK}/wlr-randr.log" "--output DSI-1 --preferred --on" \
	"unplug with the Wayland socket present restores DSI-1"
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${INTERNAL_SINK}" \
	"unplug with the Wayland socket present still restores the internal sink"

# Wayland socket absent: skip wlr-randr, but still route audio.
reset_state
echo "0" > "${WORK}/state/wayland-ready"
rm -f "${WORK}/runtime/wayland-1"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/wlr-randr.log")" "" \
	"connect without the Wayland socket does not call wlr-randr"
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${HDMI_SINK}" \
	"connect without the Wayland socket still selects the HDMI sink"

reset_state
echo "0" > "${WORK}/state/wayland-ready"
rm -f "${WORK}/runtime/wayland-1"
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/wlr-randr.log")" "" \
	"unplug without the Wayland socket does not call wlr-randr"
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"${INTERNAL_SINK}" \
	"unplug without the Wayland socket still restores the internal sink"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset Line Out 100% unmute" \
	"unplug without the Wayland socket still raises Line Out"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset DAC 100% unmute" \
	"unplug without the Wayland socket still raises DAC"

# Codecs without Line Out / DAC still get the Master fallback.
reset_state
echo "0" > "${WORK}/state/h616-controls"
echo "${HDMI_SINK}" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_not_contains "${WORK}/amixer.log" "sset Line Out" \
	"missing Line Out control is left alone"
assert_not_contains "${WORK}/amixer.log" "sset DAC" \
	"missing DAC control is left alone"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset Master 100%" \
	"missing H616 controls still apply the Master fallback"

# 050-audio raises Line Out and DAC on the H616 card before HDMI routing.
cat > "${MOCK}/systemctl" << 'EOF'
#!/bin/bash
if [ "${1:-}" = "is-active" ]; then
	echo active
	exit 0
fi
exit 0
EOF
cat > "${MOCK}/volume" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "${HDMI_TEST_VOLUME_LOG}"
EOF
cat > "${MOCK}/hdmi_sense" << 'EOF'
#!/bin/bash
exit 0
EOF
cat > "${MOCK}/handle-hdmi-hotplug" << 'EOF'
#!/bin/bash
printf 'handle-hdmi-hotplug\n' >> "${HDMI_TEST_HOTPLUG_LOG}"
EOF
cat > "${MOCK}/quantum" << 'EOF'
#!/bin/bash
exit 0
EOF
chmod 0755 "${MOCK}/systemctl" "${MOCK}/volume" "${MOCK}/hdmi_sense" "${MOCK}/handle-hdmi-hotplug" "${MOCK}/quantum"

cat > "${WORK}/boot-functions.sh" << 'EOF'
tocon() { :; }
get_setting() {
	if [ "${1:-}" = "audio.volume" ]; then
		echo 42
	fi
}
EOF

reset_state
: > "${WORK}/volume.log"
: > "${WORK}/hotplug.log"
# 050-audio calls /usr/bin helpers by absolute path. Rewrite those to
# the mock directory so the host test can observe the boot sequence.
sed -e "s|/usr/bin/|${MOCK}/|g" -e "s|/usr/sbin/quantum|${MOCK}/quantum|g" \
	"${AUDIO_BOOT}" > "${WORK}/050-audio"
PATH="${MOCK}:${PATH}" \
HDMI_FUNCTIONS_FILE="${WORK}/boot-functions.sh" \
HDMI_TEST_STATE="${WORK}/state" \
HDMI_TEST_PACTL_LOG="${WORK}/pactl.log" \
HDMI_TEST_AMIXER_LOG="${WORK}/amixer.log" \
HDMI_TEST_VOLUME_LOG="${WORK}/volume.log" \
HDMI_TEST_HOTPLUG_LOG="${WORK}/hotplug.log" \
ALSA_PRIMARY_CARD=0 \
sh "${WORK}/050-audio"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset Line Out 100% unmute" \
	"050-audio raises Line Out to 100% unmute"
assert_contains "${WORK}/amixer.log" "-c 0 -q sset DAC 100% unmute" \
	"050-audio raises DAC to 100% unmute"
assert_not_contains "${WORK}/amixer.log" "Speaker" \
	"050-audio does not force the Speaker control"
assert_contains "${WORK}/volume.log" "42" \
	"050-audio still applies the saved speaker volume"
assert_contains "${WORK}/hotplug.log" "handle-hdmi-hotplug" \
	"050-audio still runs HDMI hotplug after the mixer setup"

echo "PASS: handle-hdmi-hotplug audio switching"
