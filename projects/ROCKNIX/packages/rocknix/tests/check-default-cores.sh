#!/bin/bash
# Host check: each H700 RetroArch default core has a .so the aarch64
# image installs. A .so that is copied only in an ARCH=arm branch does
# not count. No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
RECIPE="${ROOT}/projects/ROCKNIX/packages/virtual/emulators/package.mk"
LIBRETRO="${ROOT}/projects/ROCKNIX/packages/emulators/libretro"
RUNEMU="${ROOT}/projects/ROCKNIX/packages/rocknix/sources/scripts/runemu.sh"
COREINFO="${LIBRETRO}/core-info/package.mk"
PCSX="${LIBRETRO}/pcsx_rearmed-lr/package.mk"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

if grep -n 'pcsx_rearmed32' "${RECIPE}" "${RUNEMU}" "${COREINFO}" "${PCSX}" >/dev/null; then
  grep -n 'pcsx_rearmed32' "${RECIPE}" "${RUNEMU}" "${COREINFO}" "${PCSX}" >&2
  fail "pcsx_rearmed32 is still referenced"
fi

default_core="$(awk '
  $1 == "add_emu_core" && $2 == "psx" && $3 == "retroarch" && $5 == "true" { print $4 }
' "${RECIPE}")"
if [ "${default_core}" != "pcsx_rearmed" ]; then
  fail "PlayStation default is ${default_core}, want pcsx_rearmed"
fi

# .so names copied outside an arm-only case arm).
mapfile -t SOS < <(find "${LIBRETRO}" -name package.mk -print0 | xargs -0 awk '
    FNR == 1 { arm = 0 }
    /^[[:space:]]*arm\)/ {
      if ($0 !~ /;;/)
        arm = 1
      next
    }
    arm && /^[[:space:]]*;;/ { arm = 0; next }
    arm { next }
    /^[[:space:]]*esac/ { arm = 0 }
    {
      while (match($0, /[A-Za-z0-9_+-]+_libretro\.so/)) {
        print substr($0, RSTART, RLENGTH)
        $0 = substr($0, RSTART + RLENGTH)
      }
    }
  ' | sort -u)

have_so() {
  local name="$1"
  local so
  for so in "${SOS[@]}"; do
    [ "${so}" = "${name}" ] && return 0
  done
  return 1
}

# ffmpeg is compiled into RetroArch. idtech is a folder of launch scripts.
allow() {
  case "$1" in
    ffmpeg|idtech) return 0 ;;
  esac
  return 1
}

missing=0
while read -r core; do
  [ -n "${core}" ] || continue
  so="${core}_libretro.so"
  if have_so "${so}"; then
    continue
  fi
  if allow "${core}"; then
    continue
  fi
  echo "default core ${core} has no aarch64 install of ${so}" >&2
  missing=1
done < <(awk '
  $1 == "add_emu_core" && $3 == "retroarch" && $5 == "true" { print $4 }
' "${RECIPE}" | sort -u)

# An extra .info copy must name a .so the aarch64 image installs.
while read -r info; do
  [ -n "${info}" ] || continue
  so="${info%.info}.so"
  if have_so "${so}"; then
    continue
  fi
  echo "core info ${info} is installed without ${so}" >&2
  missing=1
done < <(awk '
  /_libretro\.info/ {
    dest = $0
    name = ""
    while (match(dest, /\/[A-Za-z0-9_+-]+_libretro\.info/)) {
      name = substr(dest, RSTART + 1, RLENGTH - 1)
      dest = substr(dest, RSTART + RLENGTH)
    }
    if (name != "")
      print name
  }
' "${COREINFO}" | sort -u)

if [ "${missing}" -ne 0 ]; then
  fail "a default core or info file has no matching aarch64 .so"
fi

echo "default core install checks passed"
