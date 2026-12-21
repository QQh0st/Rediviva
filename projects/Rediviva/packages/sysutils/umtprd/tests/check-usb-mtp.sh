#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Host-side check for the MTP helper. Uses stand-in sysfs files.
# This does not talk to a USB controller or to Windows.

set -eu

ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../../../../.." && pwd)
SCRIPT="$ROOT/projects/Rediviva/packages/sysutils/umtprd/scripts/rediviva-usb-mtp"
CONF="$ROOT/projects/Rediviva/packages/sysutils/umtprd/etc/umtprd.conf"
KCONF="$ROOT/projects/Rediviva/devices/H700/linux/linux.aarch64.conf"
PHY="$ROOT/projects/Rediviva/devices/H700/patches/linux/0151-phy-fix-OTG-host-mode.patch"
PKG="$ROOT/projects/Rediviva/packages/sysutils/umtprd/package.mk"
IMAGE="$ROOT/projects/Rediviva/packages/virtual/image/package.mk"
QUIRK="$ROOT/projects/Rediviva/packages/hardware/quirks/platforms/H700/030-usb-host"
RULE="$ROOT/projects/Rediviva/devices/H700/filesystem/usr/lib/udev/rules.d/80-usb-host.rules"

fail() {
	printf 'FAIL %s\n' "$1" >&2
	exit 1
}

command -v flock >/dev/null 2>&1 || fail "flock is required"

TMP=$(mktemp -d)
cleanup() {
	if [ -f "$TMP/owners" ]; then
		while read -r pid; do
			kill "$pid" 2>/dev/null || true
		done < "$TMP/owners"
	fi
	if [ -d "$TMP/run" ]; then
		for file in "$TMP"/run/rediviva-usb-mtp.pid "$TMP"/run/rediviva-usb-mtp.watch "$TMP"/run/rediviva-usb-mtp.wait; do
			[ -f "$file" ] || continue
			kill "$(tr -d ' \n' < "$file")" 2>/dev/null || true
		done
	fi
	rm -rf "$TMP"
}
trap cleanup EXIT

SYS="$TMP/sys"
RUN="$TMP/run"
DEV="$TMP/dev"
CFG="$TMP/configfs"
ROM="$TMP/roms"
BIN="$TMP/bin"
LOG="$TMP/mount.log"
UMTP="$TMP/umtprd"
MODE="$SYS/devices/platform/soc/5100000.usb/musb-hdrc.5.auto/mode"
UDC="$SYS/class/udc/musb-hdrc.5.auto"
REG="$SYS/class/regulator/usb0-vbus/enable"
USBPSY="$SYS/class/power_supply/axp20x-usb/present"
BAT="$SYS/class/power_supply/axp717-battery/present"
ROLE="$SYS/class/usb_role/role0/role"

mkdir -p "$BIN" "$ROM" "$RUN" "$(dirname "$MODE")" "$UDC" "$(dirname "$REG")" \
	"$(dirname "$USBPSY")" "$(dirname "$BAT")"
printf '%s\n' disabled > "$REG"
printf '%s\n' 0 > "$USBPSY"
printf '%s\n' 1 > "$BAT"
printf '%s\n' host > "$MODE"

cat > "$UMTP" <<'EOF'
#!/bin/sh
sleep 60
EOF
chmod 755 "$UMTP"

cat > "$BIN/mount" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$USB_MTP_LOG"
if [ "$1" = "-t" ] && [ "$2" = functionfs ]; then
	mkdir -p "$4/ep0" "$4/ep1" "$4/ep2" "$4/ep3"
fi
exit 0
EOF
cat > "$BIN/umount" <<'EOF'
#!/bin/sh
printf '%s\n' "umount $*" >> "$USB_MTP_LOG"
exit 0
EOF
chmod 755 "$BIN/mount" "$BIN/umount"

export PATH="$BIN:$PATH"
export USB_MTP_SYS="$SYS"
export USB_MTP_RUN="$RUN"
export USB_MTP_DEV="$DEV"
export USB_MTP_CONFIGFS="$CFG"
export USB_MTP_ROM_DIR="$ROM"
export USB_MTP_UMTPRD="$UMTP"
export USB_MTP_SETTLE=0
export USB_MTP_VBUS_POLL=0.1
export USB_MTP_WAIT_DELAY=0.05
export USB_MTP_WAIT_TRIES=20
export USB_MTP_NO_KILLALL=1
export USB_MTP_SKIP_MODPROBE=1
export USB_MTP_LOG="$LOG"
export USB_MTP_SERIAL=00112233

run() {
	"$SCRIPT" "$@"
}

mode_is() {
	got=$(tr -d ' \n' < "$MODE")
	[ "$got" = "$1" ] || fail "mode is $got, wanted $1 ($2)"
}

reg_untouched() {
	got=$(tr -d ' \n' < "$REG")
	[ "$got" = disabled ] || fail "regulator enable changed to $got"
}

stop_helpers() {
	for file in "$RUN"/rediviva-usb-mtp.watch "$RUN"/rediviva-usb-mtp.wait "$RUN"/rediviva-usb-mtp.pid; do
		[ -f "$file" ] || continue
		pid=$(tr -d ' \n' < "$file")
		kill "$pid" 2>/dev/null || true
	done
}

# A sleep started inside $(...) is waited on by the substitution.
# Start it in this shell so the helper test can outlive the owner.
new_owner() {
	sleep 30 &
	OWNER=$!
	printf '%s\n' "$OWNER" >> "$TMP/owners"
}

# Boot asks for host even while a charger is present, and does not
# write the VBUS regulator. The kernel gate is what withholds 5V.
printf '%s\n' 1 > "$USBPSY"
printf '%s\n' peripheral > "$MODE"
run host
mode_is host "boot host while VBUS is present"
reg_untouched
printf '%s\n' 0 > "$USBPSY"

# Late mode node: host retries instead of giving up on the first miss.
rm -f "$MODE"
run host &
hostpid=$!
sleep 0.2
mkdir -p "$(dirname "$MODE")"
printf '%s\n' peripheral > "$MODE"
wait "$hostpid"
mode_is host "host retry sees a late mode file"

new_owner
run start "$OWNER"
mode_is peripheral "start uses the mode file"
[ -f "$RUN/rediviva-usb-mtp.active" ] || fail "active file missing after start"
[ -d "$UDC" ] || fail "udc missing"
product=$(tr -d ' \n' < "$CFG/usb_gadget/mtp/strings/0x409/product")
[ "$product" = Rediviva ] || fail "gadget product is $product"
maker=$(tr -d ' \n' < "$CFG/usb_gadget/mtp/strings/0x409/manufacturer")
[ "$maker" = Rediviva ] || fail "gadget manufacturer is $maker"
speed=$(tr -d ' \n' < "$CFG/usb_gadget/mtp/max_speed")
[ "$speed" = high-speed ] || fail "max_speed is $speed"
bound=$(tr -d ' \n' < "$CFG/usb_gadget/mtp/UDC")
[ "$bound" = musb-hdrc.5.auto ] || fail "UDC bound as $bound"
grep -q functionfs "$LOG" || fail "functionfs was not mounted"
reg_untouched

# A host call during the transfer must not yank the port back.
run host
mode_is peripheral "active transfer ignores host"

# Finish with no external VBUS returns to host and drops the gadget.
run stop
mode_is host "stop returns to host"
[ ! -f "$RUN/rediviva-usb-mtp.active" ] || fail "active file left behind"
[ ! -d "$CFG/usb_gadget/mtp" ] || fail "gadget directory left behind"
reg_untouched
if ! grep -q 'umount' "$LOG"; then
	fail "functionfs was not unmounted"
fi

# Finish while a PC is attached does not request host until present drops.
new_owner
: > "$LOG"
run start "$OWNER"
mode_is peripheral "second start"
printf '%s\n' 1 > "$USBPSY"
run stop
mode_is peripheral "stop defers host while VBUS is present"
[ ! -f "$RUN/rediviva-usb-mtp.active" ] || fail "active file remains after deferred stop"
reg_untouched
printf '%s\n' 0 > "$USBPSY"
i=0
while [ "$i" -lt 30 ]; do
	got=$(tr -d ' \n' < "$MODE")
	[ "$got" = host ] && break
	i=$((i + 1))
	sleep 0.1
done
mode_is host "waiter writes host after VBUS drops"
reg_untouched

# usb_role, when it exists, gets device/host. The mode file is left alone.
mkdir -p "$(dirname "$ROLE")"
printf '%s\n' host > "$ROLE"
printf '%s\n' untouched > "$MODE"
new_owner
run start "$OWNER"
role=$(tr -d ' \n' < "$ROLE")
[ "$role" = device ] || fail "usb_role start wrote $role"
mode_is untouched "mode file unused when usb_role exists"
run stop
role=$(tr -d ' \n' < "$ROLE")
[ "$role" = host ] || fail "usb_role stop wrote $role"
mode_is untouched "mode file still unused"
rm -f "$ROLE"
printf '%s\n' host > "$MODE"

# Missing role control fails the start and does not leave MTP active.
rm -f "$MODE"
if run start "$OWNER" 2>/dev/null; then
	fail "start succeeded without a role file"
fi
[ ! -f "$RUN/rediviva-usb-mtp.active" ] || fail "active file left after failed start"
reg_untouched
mkdir -p "$(dirname "$MODE")"
printf '%s\n' host > "$MODE"

# Launcher exit returns the port to host.
new_owner
run start "$OWNER"
mode_is peripheral "watch start"
kill "$OWNER"
wait "$OWNER" 2>/dev/null || true
i=0
while [ "$i" -lt 30 ]; do
	got=$(tr -d ' \n' < "$MODE")
	[ "$got" = host ] && break
	i=$((i + 1))
	sleep 0.1
done
mode_is host "watchdog returns to host after the owner exits"
[ ! -f "$RUN/rediviva-usb-mtp.active" ] || fail "active file left after watchdog"
reg_untouched

# A battery reporting present is not external VBUS.
printf '%s\n' 1 > "$BAT"
printf '%s\n' 0 > "$USBPSY"
new_owner
run start "$OWNER"
run stop
mode_is host "battery present does not defer host"
stop_helpers

if grep -v '^[[:space:]]*#' "$SCRIPT" | grep -q 'system.cfg'; then
	fail "script writes system.cfg"
fi
grep -q 'usb0-vbus' "$SCRIPT" && fail "script writes the VBUS regulator path"
grep -q 'product "Rediviva"' "$CONF" || fail "conf product is not Rediviva"
grep -q 'storage "/storage/roms"  "Roms"' "$CONF" || fail "conf storage is not Roms"
grep -q 'CONFIG_USB_CONFIGFS_F_FS=y' "$KCONF" || fail "FunctionFS configfs is off"
grep -q '# CONFIG_USB_CONFIGFS_MASS_STORAGE is not set' "$KCONF" || fail "mass storage configfs was enabled"
grep -q '# CONFIG_USB_FUNCTIONFS is not set' "$KCONF" || fail "legacy functionfs gadget was enabled"
grep -q 'vbus_det == 0' "$PHY" || fail "phy patch does not gate VBUS"
grep -q 'MUSB mode file' "$PHY" || fail "phy patch does not honor the mode file"
grep -q 'umtprd' "$IMAGE" || fail "image package does not depend on umtprd"
grep -q 'PKG_VERSION="1.6.8"' "$PKG" || fail "package is not uMTP 1.6.8"
grep -q 'e0b3c308016595a5d956eaaa086d3bfe4c9af2270857181695338df9affb3574' "$PKG" || fail "package checksum changed"
grep -q 'viveris/uMTP-Responder' "$PKG" || fail "package source is not uMTP-Responder"
grep -q 'rediviva-usb-mtp host' "$QUIRK" || fail "boot quirk does not call the helper"
grep -q 'rediviva-usb-mtp host' "$RULE" || fail "udev rule does not call the helper"
grep -q 'ATTR{role}="host"' "$RULE" && fail "udev rule still forces host"

printf '%s\n' OK
stop_helpers
exit 0
