#!/bin/bash
# Host check for handle-hdmi-hotplug PipeWire routing. No firmware image
# is built. pactl, wlr-randr, pgrep, and killall are mocked.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="${ROOT}/sources/scripts/handle-hdmi-hotplug"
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

bash -n "${SCRIPT}"

MOCK="${WORK}/bin"
mkdir -p "${MOCK}" "${WORK}/state"

# Shared mock state. Each case resets these files.
reset_state() {
	rm -rf "${WORK}/state"
	mkdir -p "${WORK}/state"
	: > "${WORK}/pactl.log"
	: > "${WORK}/wlr-randr.log"
	: > "${WORK}/killall.log"
	echo "connected" > "${WORK}/hdmi-status.last"
	echo "alsa_output.internal" > "${WORK}/state/default-sink"
	echo "1" > "${WORK}/state/hdmi-sink-present"
	echo "1" > "${WORK}/state/hdmi-card-present"
	echo "off" > "${WORK}/state/hdmi-profile"
	echo "0" > "${WORK}/state/pactl-fail"
	printf '12\n34\n' > "${WORK}/state/sink-inputs"
}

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

cat > "${MOCK}/pgrep" << 'EOF'
#!/bin/bash
exit 0
EOF

cat > "${MOCK}/killall" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "${HDMI_TEST_KILLALL_LOG}"
exit 0
EOF

chmod 0755 "${MOCK}/pactl" "${MOCK}/wlr-randr" "${MOCK}/pgrep" "${MOCK}/killall"

run_hotplug() {
	PATH="${MOCK}:${PATH}" \
	HDMI_STATUS_FILE="${WORK}/hdmi-status.last" \
	HDMI_TEST_STATE="${WORK}/state" \
	HDMI_TEST_PACTL_LOG="${WORK}/pactl.log" \
	HDMI_TEST_WLR_LOG="${WORK}/wlr-randr.log" \
	HDMI_TEST_KILLALL_LOG="${WORK}/killall.log" \
	PACTL_TIMEOUT=2 \
	sh "${SCRIPT}"
}

# HDMI connect switches to the HDMI sink and moves existing inputs.
reset_state
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback" \
	"HDMI connect selects the HDMI sink"
assert_contains "${WORK}/state/moved-inputs" "12 -> alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback" \
	"HDMI connect moves sink-input 12"
assert_contains "${WORK}/state/moved-inputs" "34 -> alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback" \
	"HDMI connect moves sink-input 34"
assert_contains "${WORK}/wlr-randr.log" "--output HDMI-A-1 --preferred --on" \
	"HDMI connect still switches the HDMI output on"

# HDMI card present with profile off: activate a playback profile first.
reset_state
echo "0" > "${WORK}/state/hdmi-sink-present"
echo "off" > "${WORK}/state/hdmi-profile"
echo "connected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_contains "${WORK}/pactl.log" "set-card-profile alsa_card._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1 output:hdmi-stereo" \
	"HDMI connect activates the HDMI card profile"
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback" \
	"HDMI connect uses the sink created by the profile change"

# HDMI disconnect restores the internal H616 codec sink.
reset_state
echo "alsa_output._sys_devices_platform_soc_ahub1_mach_hdmi_sound_card1.stereo-fallback" > "${WORK}/state/default-sink"
echo "disconnected" > "${WORK}/hdmi-status.last"
run_hotplug
assert_eq "$(cat "${WORK}/state/default-sink")" \
	"alsa_output._sys_devices_platform_soc_5096000.codec_sound_card0.stereo-fallback" \
	"HDMI disconnect restores the H616 codec sink"
assert_contains "${WORK}/state/moved-inputs" "12 -> alsa_output._sys_devices_platform_soc_5096000.codec_sound_card0.stereo-fallback" \
	"HDMI disconnect moves sink-input 12 back"
assert_contains "${WORK}/wlr-randr.log" "--output DSI-1 --preferred --on" \
	"HDMI disconnect still restores the panel output"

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

echo "PASS: handle-hdmi-hotplug audio switching"
