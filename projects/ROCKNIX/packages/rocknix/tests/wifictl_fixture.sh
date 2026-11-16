#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host fixture for wifictl status, list, and netplay profile files.
# Failure text does not include a passphrase.

set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
wifictl="${root}/sources/scripts/wifictl"
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

bin="${work}/bin"
state="${work}/state"
sys="${work}/sys"
iwd="${work}/iwd"
mkdir -p "${bin}" "${state}" "${sys}" "${iwd}"

cat > "${bin}/iw" <<'EOF'
#!/bin/sh
cmd="${3:-}"
case "${cmd}" in
  link)
    if [ -s "${WIFICTL_STUB_STATE}/ssid" ]; then
      printf 'SSID: %s\n' "$(cat "${WIFICTL_STUB_STATE}/ssid")"
    fi
    ;;
  info)
    printf 'type %s\n' "$(cat "${WIFICTL_STUB_STATE}/type" 2>/dev/null || echo managed)"
    ;;
  scan)
    cat "${WIFICTL_STUB_STATE}/scan"
    ;;
esac
exit 0
EOF

cat > "${bin}/iwctl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "${WIFICTL_STUB_STATE}/iwctl.log"
if [ "$1" = "station" ] && [ "$3" = "connect" ]; then
  printf '%s' "$4" > "${WIFICTL_STUB_STATE}/ssid"
fi
if [ "$1" = "ap" ] && [ "$3" = "stop" ]; then
  printf '%s' managed > "${WIFICTL_STUB_STATE}/type"
fi
if [ "$1" = "station" ] && [ "$3" = "disconnect" ]; then
  : > "${WIFICTL_STUB_STATE}/ssid"
fi
exit 0
EOF

cat > "${bin}/ip" <<'EOF'
#!/bin/sh
if [ "$1" = "-4" ] && [ "$2" = "-o" ]; then
  echo "2: wlan0 inet 192.168.1.20/24"
  exit 0
fi
if [ "$1" = "-4" ] && [ "$2" = "route" ]; then
  echo "default via 192.168.1.1 dev wlan0"
  exit 0
fi
exit 0
EOF

cat > "${bin}/resolvectl" <<'EOF'
#!/bin/sh
echo "Link 3 (wlan0): 1.1.1.1"
EOF

cat > "${bin}/rfkill" <<'EOF'
#!/bin/sh
exit 0
EOF

cat > "${bin}/get_setting" <<'EOF'
#!/bin/sh
if [ "$1" = "wifi.adhoc.id" ]; then
  printf '%s\n' "${FAKE_ADHOC_ID:-2}"
fi
exit 0
EOF

chmod 0755 "${bin}/"*

mkdir -p "${sys}/wlan0/device" "${sys}/wlan1/device"
ln -s ../../../bus/sdio "${sys}/wlan0/device/subsystem"
ln -s ../../../bus/usb "${sys}/wlan1/device/subsystem"
printf '%s\n' 'aa:bb:cc:dd:ee:ff' > "${sys}/wlan0/address"
printf '%s\n' 'Cafe' > "${state}/ssid"
printf '%s\n' managed > "${state}/type"
cat > "${state}/scan" <<'EOF'
	SSID: Other
	capability: ESS Privacy
	SSID: OpenAir
	capability: ESS
	SSID: NETPLAY_AP
	capability: ESS Privacy
	SSID: Cafe
	capability: ESS Privacy
EOF
printf '%s\n' 'KEEP' > "${iwd}/Home.psk"
printf '%s\n' '[Settings]' > "${iwd}/Guest.open"
printf '%s\n' 'skip' > "${iwd}/NETPLAY_AP.psk"
chmod 0600 "${iwd}/Home.psk" "${iwd}/Guest.open" "${iwd}/NETPLAY_AP.psk"

run_ctl() {
  env -u FAKE_ADHOC_ID \
    PATH="${bin}:${PATH}" \
    WIFICTL_STUB_STATE="${state}" \
    WIFICTL_IWD_DIR="${iwd}" \
    WIFICTL_SYS_NET="${sys}" \
    WIFICTL_BACKUP_ROOT="${work}" \
    "${wifictl}" "$@"
}

out="${work}/out"
err="${work}/err"

run_ctl status > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
state connected
iface wlan0
ssid Cafe
ipv4 192.168.1.20
gateway 192.168.1.1
dns 1.1.1.1
mac aa:bb:cc:dd:ee:ff
EOF
cmp -s "${out}" "${work}/expect" || { echo "status mismatch"; exit 1; }

run_ctl list > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
connected psk Cafe
known open Guest
known psk Home
seen open OpenAir
seen psk Other
EOF
cmp -s "${out}" "${work}/expect" || { echo "list mismatch"; exit 1; }

empty="${work}/empty-sys"
mkdir -p "${empty}"
if WIFICTL_SYS_NET="${empty}" PATH="${bin}:${PATH}" WIFICTL_STUB_STATE="${state}" \
  WIFICTL_IWD_DIR="${iwd}" "${wifictl}" status > "${out}" 2> "${err}"; then
  echo "no-adapter status exited 0"
  exit 1
fi
if ! grep -q '^state no-adapter$' "${out}"; then
  echo "no-adapter state missing"
  exit 1
fi

: > "${err}"
: > "${out}"
run_ctl ap-start > "${out}" 2> "${err}"
if grep -F -q -e Rediviva "${out}" "${err}" "${state}/iwctl.log"; then
  echo "passphrase appeared on output"
  exit 1
fi
mode=$(stat -c %a "${iwd}/ap/NETPLAY_AP.ap")
if [ "${mode}" != "600" ]; then
  echo "ap profile mode ${mode}"
  exit 1
fi
cat > "${work}/expect" <<'EOF'
[Security]
Passphrase=Rediviva

[IPv4]
Address=192.168.80.1
Netmask=255.255.255.0
EOF
cmp -s "${iwd}/ap/NETPLAY_AP.ap" "${work}/expect" || { echo "ap profile mismatch"; exit 1; }

: > "${state}/iwctl.log"
: > "${out}"
: > "${err}"
PATH="${bin}:${PATH}" \
  WIFICTL_STUB_STATE="${state}" \
  WIFICTL_IWD_DIR="${iwd}" \
  WIFICTL_SYS_NET="${sys}" \
  FAKE_ADHOC_ID=7 \
  "${wifictl}" ap-join > "${out}" 2> "${err}"
if grep -F -q -e Rediviva "${out}" "${err}" "${state}/iwctl.log"; then
  echo "passphrase appeared on output"
  exit 1
fi
mode=$(stat -c %a "${iwd}/NETPLAY_AP.psk")
if [ "${mode}" != "600" ]; then
  echo "client profile mode ${mode}"
  exit 1
fi
cat > "${work}/expect" <<'EOF'
[Security]
Passphrase=Rediviva

[Settings]
AutoConnect=false

[IPv4]
Address=192.168.80.7
Netmask=255.255.255.0
Gateway=192.168.80.1
EOF
cmp -s "${iwd}/NETPLAY_AP.psk" "${work}/expect" || { echo "client profile mismatch"; exit 1; }

if FAKE_ADHOC_ID=1 PATH="${bin}:${PATH}" \
  WIFICTL_STUB_STATE="${state}" \
  WIFICTL_IWD_DIR="${iwd}" \
  WIFICTL_SYS_NET="${sys}" \
  "${wifictl}" ap-join > "${out}" 2> "${err}"; then
  echo "id 1 was accepted"
  exit 1
fi

run_ctl ap-stop > "${out}" 2> "${err}"
if [ -e "${iwd}/NETPLAY_AP.psk" ]; then
  echo "client profile remained after ap-stop"
  exit 1
fi

echo "wifictl fixture ok"
