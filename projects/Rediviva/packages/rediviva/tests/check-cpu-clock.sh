#!/bin/bash
# Host check for the per-game CPU clock. No firmware image is built.
# Fake sysfs stands in for /sys/devices/system/cpu/cpufreq.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO="$(cd "${ROOT}/../../../.." && pwd)"
RUNEMU="${ROOT}/sources/scripts/runemu.sh"
CPU="${ROOT}/sources/scripts/cpu-clock.sh"
LAUNCH_ENV="${ROOT}/sources/scripts/launch-env.sh"
FREQ="${ROOT}/profile.d/099-freqfunctions"
FUNCTIONS="${ROOT}/profile.d/001-functions"
PERFMODE="${ROOT}/autostart/008-perfmode"
POST="${ROOT}/sources/post-update"
SUSPEND="${ROOT}/sources/scripts/rediviva-fake-suspend"
TEMPLATE="${ROOT}/config/system/configs/system.cfg"
RACFG="${REPO}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch.cfg"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}" /tmp/.retroarch.cfg /tmp/shader /tmp/.retroarch.lock /tmp/.process-kill-data' EXIT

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

dump_sys() {
  local root="$1"
  echo "--- sysfs ${root} ---" >&2
  find "${root}" -type f -print | sort | while read -r f; do
    printf '%s %s\n' "${f#"${root}/"}" "$(cat "${f}")" >&2
  done
}

bash -n "${CPU}"
bash -n "${RUNEMU}"
bash -n "${LAUNCH_ENV}"
bash -n "${FREQ}"
bash -n "${FUNCTIONS}"
bash -n "${PERFMODE}"
bash -n "${POST}"
bash -n "${SUSPEND}"

if grep -E '^performance$' "${RUNEMU}"; then
  fail "runemu still forces the performance governor"
fi
if grep -vE '^[[:space:]]*#' "${CPU}" "${RUNEMU}" "${PERFMODE}" | grep -E 'turbomode|enable\.turbo-mode'; then
  fail "clock path uses turbomode or enable.turbo-mode"
fi
if grep -n '1512000' "${CPU}"; then
  fail "boost clock is a hardcoded frequency"
fi
grep -q '/usr/bin/cpu-clock.sh restore' "${PERFMODE}" || fail "boot does not restore a leftover snapshot"
grep -q 'cpu-clock.sh default-governor' "${PERFMODE}" || fail "fresh default does not ask for the governor"
grep -q 'set_setting system.cpugovernor "${NEWGOV}"' "${PERFMODE}" || fail "fresh default does not store the chosen governor"
grep -q 'set_setting system.cpugovernor performance' "${PERFMODE}" || fail "performance fallback was removed"
if grep -q "awk '/ondemand/" "${PERFMODE}"; then
  fail "fresh default still keys off ondemand only"
fi
grep -q 'rediviva_cpu_migrate_governor' "${POST}" || fail "post-update does not migrate the governor"
grep -q '/storage/.config/.schedutil_migration_done' "${CPU}" || fail "migration marker path changed"
grep -q 'rediviva_cpu_restore' "${FUNCTIONS}" || fail "exit trap does not restore the cpu policy"
if grep -q 'PRE_SUSPEND_CPU_GOVERNOR="ondemand"' "${SUSPEND}"; then
  fail "resume still falls back to ondemand"
fi
grep -q 'n64.maxcpuclock=0' "${TEMPLATE}" || fail "system.cfg is missing the off example"
grep -q 'psx.maxcpuclock=1' "${TEMPLATE}" || fail "system.cfg is missing the on example"
grep -q 'gb\["Tetris (World).gb"\].maxcpuclock=1' "${TEMPLATE}" || fail "system.cfg is missing the per-game example"
grep -q 'n64\["Cruis'"'"'n USA (USA).z64"\].cpugovernor=ondemand' "${TEMPLATE}" || fail "system.cfg is missing the governor example"
grep -q 'schedutil when the kernel lists it' "${TEMPLATE}" || fail "system.cfg does not name schedutil as the default"
grep -q 'nes.cpugovernor=ondemand' "${TEMPLATE}" || fail "system.cfg is missing the explicit ondemand example"

# Highest boost step is the largest number, not the last token and not a fixed clock.
# shellcheck disable=SC1090
. "${CPU}"

# Defaults: those five systems, and no others. No system.cfg line is set.
for system in n64 dreamcast psp saturn nds; do
  rediviva_cpu_wants_boost "${system}" "Game.rom" || fail "${system} should default the boost clock on"
done
for system in nes gb psx n64dd arcade pspminis naomi atomiswave; do
  if rediviva_cpu_wants_boost "${system}" "Game.rom"; then
    fail "${system} should default the boost clock off"
  fi
done

TOPF="${WORK}/freqs"
printf '%s\n' '900000 1800000 1512000' > "${TOPF}"
assert_eq "$(rediviva_cpu_boost_top "${TOPF}")" "1800000" "highest boost step"
assert_eq "$(rediviva_cpu_boost_top "${WORK}/missing-freqs")" "" "missing boost list"

seed_sys() {
  local root="$1"
  local with_boost="${2:-yes}"
  rm -rf "${root}"
  mkdir -p "${root}/policy0" "${root}/policy1"
  if [ "${with_boost}" = "yes" ]; then
    printf '0\n' > "${root}/boost"
    printf '0\n' > "${root}/policy0/boost"
    printf '900000 1800000 1512000\n' > "${root}/policy0/scaling_boost_frequencies"
    printf '1800000 1000000\n' > "${root}/policy1/scaling_boost_frequencies"
  fi
  printf 'schedutil\n' > "${root}/policy0/scaling_governor"
  printf '1416000\n' > "${root}/policy0/scaling_max_freq"
  printf 'powersave\n' > "${root}/policy1/scaling_governor"
  printf '1000000\n' > "${root}/policy1/scaling_max_freq"
  printf 'ondemand performance powersave schedutil\n' > "${root}/policy0/scaling_available_governors"
  printf 'ondemand performance powersave schedutil\n' > "${root}/policy1/scaling_available_governors"
}

readf() {
  tr -d '[:space:]' < "$1"
}

STUB="${WORK}/retroarch"
cat > "${STUB}" << 'EOF'
#!/bin/bash
{
  printf 'gov0=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy0/scaling_governor")"
  printf 'max0=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy0/scaling_max_freq")"
  printf 'gov1=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy1/scaling_governor")"
  printf 'max1=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy1/scaling_max_freq")"
  if [ -f "${REDIVIVA_CPUFREQ_ROOT}/boost" ]; then
    printf 'boost=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/boost")"
  else
    printf 'boost=missing\n'
  fi
  if [ -f "${REDIVIVA_CPUFREQ_ROOT}/policy0/boost" ]; then
    printf 'pboost=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy0/boost")"
  else
    printf 'pboost=missing\n'
  fi
} > "${STUB_CPU}"
exit 0
EOF
chmod +x "${STUB}"

cp "${TEMPLATE}" "${WORK}/base.cfg"
printf '%s\n' 'system.cpugovernor=schedutil' >> "${WORK}/base.cfg"
cp "${WORK}/base.cfg" "${WORK}/game.cfg"
printf '%s\n' 'n64["Cruis'"'"'n USA (USA).z64"].cpugovernor=ondemand' >> "${WORK}/game.cfg"
cp "${WORK}/base.cfg" "${WORK}/off.cfg"
printf '%s\n' 'n64.maxcpuclock=0' >> "${WORK}/off.cfg"
cp "${WORK}/base.cfg" "${WORK}/lighton.cfg"
printf '%s\n' 'nes.maxcpuclock=1' >> "${WORK}/lighton.cfg"
cp "${WORK}/base.cfg" "${WORK}/sysgov.cfg"
printf '%s\n' 'nes.cpugovernor=ondemand' >> "${WORK}/sysgov.cfg"

N64_ROM="${WORK}/roms/Cruis'n USA (USA).z64"
NES_ROM="${WORK}/roms/Light (USA).nes"
mkdir -p "${WORK}/roms" "${WORK}/bezels"
: > "${N64_ROM}"
: > "${NES_ROM}"

run_emu() {
  local platform="$1"
  local rom="$2"
  local cfg="$3"
  local sys="$4"
  local state="$5"
  local label="$6"
  local dir="${WORK}/emu-${label}"
  mkdir -p "${dir}"
  cp "${RACFG}" "${dir}/retroarch.cfg"
  rm -f /tmp/.retroarch.cfg
  # A pre-written snapshot is the killed-game case. Do not delete it here.
  set +e
  J_CONF="${cfg}" \
    UI_SERVICE="sway.service onion-launcher.service" \
    QUIRK_DEVICE="dry-run" \
    RETROARCH_PATH="${dir}" \
    RETROARCH_BIN="${STUB}" \
    REDIVIVA_LOG_DIR="${dir}" \
    REDIVIVA_CPUFREQ_ROOT="${sys}" \
    REDIVIVA_CPU_STATE_FILE="${state}" \
    ROMS_DIR="${WORK}/roms" \
    BEZEL_DIR="${WORK}/bezels" \
    STUB_CPU="${dir}/during.txt" \
    bash "${RUNEMU}" "${rom}" "-P${platform}" "--core=nestopia" --emulator=retroarch \
      >"${dir}/stdout.txt" 2>"${dir}/stderr.txt"
  local rc=$?
  set -e
  if [ "${rc}" -ne 0 ]; then
    echo "--- stdout ---" >&2
    cat "${dir}/stdout.txt" >&2
    echo "--- stderr ---" >&2
    cat "${dir}/stderr.txt" >&2
    dump_sys "${sys}"
    fail "${label} runemu exited ${rc}"
  fi
  if [ ! -f "${dir}/during.txt" ]; then
    echo "--- stderr ---" >&2
    cat "${dir}/stderr.txt" >&2
    fail "${label} emulator did not run"
  fi
  printf '%s\n' "${dir}"
}

expect_restored() {
  local sys="$1"
  local state="$2"
  local label="$3"
  assert_eq "$(readf "${sys}/policy0/scaling_governor")" "schedutil" "${label} policy0 governor restored"
  assert_eq "$(readf "${sys}/policy0/scaling_max_freq")" "1416000" "${label} policy0 max restored"
  assert_eq "$(readf "${sys}/policy1/scaling_governor")" "powersave" "${label} policy1 governor restored"
  assert_eq "$(readf "${sys}/policy1/scaling_max_freq")" "1000000" "${label} policy1 max restored"
  if [ -f "${sys}/boost" ]; then
    assert_eq "$(readf "${sys}/boost")" "0" "${label} boost restored"
  fi
  if [ -f "${sys}/policy0/boost" ]; then
    assert_eq "$(readf "${sys}/policy0/boost")" "0" "${label} policy boost restored"
  fi
  if [ -f "${state}" ]; then
    fail "${label} left a snapshot behind"
  fi
}

during() {
  local dir="$1"
  local key="$2"
  awk -F= -v key="${key}" '$1 == key { print $2; exit }' "${dir}/during.txt"
}

# Heavy system: performance, boost, highest step, then the saved cap comes back.
SYS="${WORK}/sys-heavy"
STATE="${WORK}/state-heavy"
seed_sys "${SYS}"
heavy="$(run_emu n64 "${N64_ROM}" "${WORK}/base.cfg" "${SYS}" "${STATE}" heavy)"
assert_eq "$(during "${heavy}" gov0)" "performance" "heavy policy0 governor"
assert_eq "$(during "${heavy}" gov1)" "performance" "heavy policy1 governor"
assert_eq "$(during "${heavy}" max0)" "1800000" "heavy policy0 max is the highest step"
assert_eq "$(during "${heavy}" max1)" "1800000" "heavy policy1 max is the highest step"
assert_eq "$(during "${heavy}" boost)" "1" "heavy boost"
assert_eq "$(during "${heavy}" pboost)" "1" "heavy policy boost"
expect_restored "${SYS}" "${STATE}" "heavy"

# Light system: system governor, normal max clock, boost left off.
SYS="${WORK}/sys-light"
STATE="${WORK}/state-light"
seed_sys "${SYS}"
light="$(run_emu nes "${NES_ROM}" "${WORK}/base.cfg" "${SYS}" "${STATE}" light)"
assert_eq "$(during "${light}" gov0)" "schedutil" "light policy0 governor"
assert_eq "$(during "${light}" gov1)" "schedutil" "light policy1 governor"
assert_eq "$(during "${light}" max0)" "1416000" "light policy0 max unchanged"
assert_eq "$(during "${light}" max1)" "1000000" "light policy1 max unchanged"
assert_eq "$(during "${light}" boost)" "0" "light boost stays off"
expect_restored "${SYS}" "${STATE}" "light"

# A governor on the system replaces the system governor and does not boost.
SYS="${WORK}/sys-nesgov"
STATE="${WORK}/state-nesgov"
seed_sys "${SYS}"
nesgov="$(run_emu nes "${NES_ROM}" "${WORK}/sysgov.cfg" "${SYS}" "${STATE}" nesgov)"
assert_eq "$(during "${nesgov}" gov0)" "ondemand" "per-system governor wins"
assert_eq "$(during "${nesgov}" max0)" "1416000" "per-system governor does not raise the max clock"
assert_eq "$(during "${nesgov}" boost)" "0" "per-system governor does not enable boost"
expect_restored "${SYS}" "${STATE}" "per-system governor"

# A per-game governor replaces performance. The boost clock stays on.
SYS="${WORK}/sys-game"
STATE="${WORK}/state-game"
seed_sys "${SYS}"
game="$(run_emu n64 "${N64_ROM}" "${WORK}/game.cfg" "${SYS}" "${STATE}" game)"
assert_eq "$(during "${game}" gov0)" "ondemand" "per-game governor wins"
assert_eq "$(during "${game}" max0)" "1800000" "per-game governor still raises the max clock"
assert_eq "$(during "${game}" boost)" "1" "per-game governor still enables boost"
expect_restored "${SYS}" "${STATE}" "per-game"

# An explicit off leaves a heavy system on the system governor.
SYS="${WORK}/sys-off"
STATE="${WORK}/state-off"
seed_sys "${SYS}"
off="$(run_emu n64 "${N64_ROM}" "${WORK}/off.cfg" "${SYS}" "${STATE}" off)"
assert_eq "$(during "${off}" gov0)" "schedutil" "maxcpuclock=0 uses the system governor"
assert_eq "$(during "${off}" max0)" "1416000" "maxcpuclock=0 leaves the max clock"
assert_eq "$(during "${off}" boost)" "0" "maxcpuclock=0 leaves boost off"
expect_restored "${SYS}" "${STATE}" "maxcpuclock off"

# An explicit on gives a light system the boost clock.
SYS="${WORK}/sys-on"
STATE="${WORK}/state-on"
seed_sys "${SYS}"
on="$(run_emu nes "${NES_ROM}" "${WORK}/lighton.cfg" "${SYS}" "${STATE}" on)"
assert_eq "$(during "${on}" gov0)" "performance" "maxcpuclock=1 uses performance"
assert_eq "$(during "${on}" max0)" "1800000" "maxcpuclock=1 raises the max clock"
assert_eq "$(during "${on}" boost)" "1" "maxcpuclock=1 enables boost"
expect_restored "${SYS}" "${STATE}" "maxcpuclock on"

# No boost file and no frequency list: set the governor, skip the missing steps.
SYS="${WORK}/sys-miss"
STATE="${WORK}/state-miss"
seed_sys "${SYS}" no
miss="$(run_emu n64 "${N64_ROM}" "${WORK}/base.cfg" "${SYS}" "${STATE}" miss)"
assert_eq "$(during "${miss}" gov0)" "performance" "missing sysfs still sets the governor"
assert_eq "$(during "${miss}" max0)" "1416000" "missing boost list does not change the max clock"
assert_eq "$(during "${miss}" boost)" "missing" "missing boost file stays missing"
if [ -e "${SYS}/boost" ]; then
  fail "missing boost file was created"
fi
expect_restored "${SYS}" "${STATE}" "missing sysfs"

# Next launch: a leftover snapshot is applied before the new game's policy.
# The stuck 1800000 cap must not survive into the light game.
SYS="${WORK}/sys-next"
STATE="${WORK}/state-next"
seed_sys "${SYS}"
export REDIVIVA_CPUFREQ_ROOT="${SYS}"
export REDIVIVA_CPU_STATE_FILE="${STATE}"
rediviva_cpu_save
printf '1\n' > "${SYS}/boost"
printf '1\n' > "${SYS}/policy0/boost"
printf 'performance\n' > "${SYS}/policy0/scaling_governor"
printf 'performance\n' > "${SYS}/policy1/scaling_governor"
printf '1800000\n' > "${SYS}/policy0/scaling_max_freq"
printf '1800000\n' > "${SYS}/policy1/scaling_max_freq"
unset REDIVIVA_CPUFREQ_ROOT REDIVIVA_CPU_STATE_FILE
next="$(run_emu nes "${NES_ROM}" "${WORK}/base.cfg" "${SYS}" "${STATE}" next)"
assert_eq "$(during "${next}" max0)" "1416000" "next launch clears the stuck max clock"
assert_eq "$(during "${next}" max1)" "1000000" "next launch restores policy1 max before the game"
assert_eq "$(during "${next}" boost)" "0" "next launch clears the stuck boost"
assert_eq "$(during "${next}" gov0)" "schedutil" "next launch then uses the system governor"
expect_restored "${SYS}" "${STATE}" "next launch"

# Boot uses the same restore. It does not apply a game policy.
SYS="${WORK}/sys-boot"
STATE="${WORK}/state-boot"
seed_sys "${SYS}"
export REDIVIVA_CPUFREQ_ROOT="${SYS}"
export REDIVIVA_CPU_STATE_FILE="${STATE}"
rediviva_cpu_save
printf '1\n' > "${SYS}/boost"
printf 'performance\n' > "${SYS}/policy0/scaling_governor"
printf '1800000\n' > "${SYS}/policy0/scaling_max_freq"
bash "${CPU}" restore
unset REDIVIVA_CPUFREQ_ROOT REDIVIVA_CPU_STATE_FILE
expect_restored "${SYS}" "${STATE}" "boot restore"

# The exit trap calls the same restore. SIGKILL cannot, which is why the
# snapshot survives for the next launch and for boot.
SYS="${WORK}/sys-trap"
STATE="${WORK}/state-trap"
seed_sys "${SYS}"
export REDIVIVA_CPUFREQ_ROOT="${SYS}"
export REDIVIVA_CPU_STATE_FILE="${STATE}"
rediviva_cpu_save
printf '1\n' > "${SYS}/boost"
printf '1800000\n' > "${SYS}/policy0/scaling_max_freq"
bash -c '
  set -euo pipefail
  . "'"${CPU}"'"
  . "'"${FUNCTIONS}"'"
  rediviva_exit_trap
' >"${WORK}/trap.out" 2>"${WORK}/trap.err" || true
unset REDIVIVA_CPUFREQ_ROOT REDIVIVA_CPU_STATE_FILE
expect_restored "${SYS}" "${STATE}" "exit trap"

# Fresh default. The governors file is one line of names. A name has to
# be its own word, and a missing file uses the performance branch.
default_gov() {
  local avail="$1"
  local label="$2"
  local sys="${WORK}/default-${label}"
  mkdir -p "${sys}/policy0"
  if [ "${avail}" != "missing" ]; then
    printf '%s\n' "${avail}" > "${sys}/policy0/scaling_available_governors"
  fi
  REDIVIVA_CPUFREQ_ROOT="${sys}" bash "${CPU}" default-governor
}

assert_eq "$(default_gov 'conservative ondemand userspace powersave performance schedutil' listed)" "schedutil" "fresh default is schedutil"
assert_eq "$(default_gov 'ondemand performance powersave' nosched)" "ondemand" "missing schedutil falls back to ondemand"
assert_eq "$(default_gov 'myschedutil ondemand' substring)" "ondemand" "schedutil must be its own word"
assert_eq "$(default_gov 'performance powersave' neither)" "performance" "neither schedutil nor ondemand uses performance"
assert_eq "$(default_gov missing nofile)" "performance" "missing governors file uses performance"

# One-time migration. The marker is what makes a later ondemand stay.
migrate_once() {
  local label="$1"
  local start="$2"
  local avail="$3"
  local mark="${WORK}/mark-${label}"
  local cfg="${WORK}/gov-${label}"
  local sys="${WORK}/govsys-${label}"
  rm -f "${mark}"
  mkdir -p "${sys}/policy0"
  if [ -n "${avail}" ]; then
    printf '%s\n' "${avail}" > "${sys}/policy0/scaling_available_governors"
  fi
  printf '%s' "${start}" > "${cfg}"
  (
    set -euo pipefail
    get_setting() {
      cat "${cfg}"
    }
    set_setting() {
      printf '%s' "$2" > "${cfg}"
    }
    REDIVIVA_CPUFREQ_ROOT="${sys}" \
      REDIVIVA_CPU_MIGRATE_MARK="${mark}" \
      rediviva_cpu_migrate_governor
  )
  printf '%s' "${mark}"
}

mark="$(migrate_once ondemand-once ondemand 'ondemand performance schedutil')"
assert_eq "$(cat "${WORK}/gov-ondemand-once")" "schedutil" "ondemand migrates to schedutil"
[ -f "${mark}" ] || fail "ondemand migration did not set the marker"
printf '%s' ondemand > "${WORK}/gov-ondemand-once"
(
  set -euo pipefail
  get_setting() { cat "${WORK}/gov-ondemand-once"; }
  set_setting() { printf '%s' "$2" > "${WORK}/gov-ondemand-once"; }
  REDIVIVA_CPUFREQ_ROOT="${WORK}/govsys-ondemand-once" \
    REDIVIVA_CPU_MIGRATE_MARK="${mark}" \
    rediviva_cpu_migrate_governor
)
assert_eq "$(cat "${WORK}/gov-ondemand-once")" "ondemand" "a later ondemand stays"

mark="$(migrate_once powersave powersave 'ondemand performance schedutil')"
assert_eq "$(cat "${WORK}/gov-powersave")" "powersave" "powersave is untouched"
[ -f "${mark}" ] || fail "powersave migration did not set the marker"

mark="$(migrate_once no-sched ondemand 'ondemand performance powersave')"
assert_eq "$(cat "${WORK}/gov-no-sched")" "ondemand" "migration does not write schedutil when it is missing"
[ -f "${mark}" ] || fail "fallback migration did not set the marker"

mark="$(migrate_once empty '' 'ondemand performance schedutil')"
assert_eq "$(cat "${WORK}/gov-empty")" "" "an empty governor is not filled by the migration"
[ -f "${mark}" ] || fail "empty migration did not set the marker"

# Four CPU directories plus the global online file. The old find counted 5.
CPUSYS="${WORK}/cpusys"
mkdir -p "${CPUSYS}/cpu0" "${CPUSYS}/cpu1" "${CPUSYS}/cpu2" "${CPUSYS}/cpu3" "${CPUSYS}/cpufreq"
printf '0-3\n' > "${CPUSYS}/online"
printf '0-3\n' > "${CPUSYS}/possible"
for n in 0 1 2 3; do
  printf '9\n' > "${CPUSYS}/cpu${n}/online"
done
online_names="$(find "${CPUSYS}" -name online | wc -l | tr -d '[:space:]')"
assert_eq "${online_names}" "5" "fake tree includes the global online file"
(
  set -euo pipefail
  # shellcheck disable=SC1090
  . "${FREQ}"
  export REDIVIVA_CPU_SYS_ROOT="${CPUSYS}"
  assert_eq() {
    local got="$1" want="$2" label="$3"
    if [ "${got}" != "${want}" ]; then
      echo "FAIL: ${label}: got [${got}] want [${want}]" >&2
      exit 1
    fi
  }
  assert_eq "$(cpu_core_count)" "4" "core count ignores the global online file"
  assert_eq "$(get_threads)" "$(printf '%s\n' 1 2 3 4 all default)" "thread list is four cores"
  set_online_threads 4 0
  [ ! -e "${CPUSYS}/cpu4" ] || { echo "FAIL: requesting 4 cores wrote cpu4" >&2; exit 1; }
  for n in 0 1 2 3; do
    assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu${n}/online")" "1" "four cores online cpu${n}"
  done
  set_online_threads 2 0
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu0/online")" "1" "two cores keeps cpu0"
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu1/online")" "1" "two cores keeps cpu1"
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu2/online")" "0" "two cores offlines cpu2"
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu3/online")" "0" "two cores offlines cpu3"
  set_online_threads 0 0
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu0/online")" "1" "zero keeps cpu0"
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu1/online")" "0" "zero offlines cpu1"
  set_online_threads all 1
  for n in 0 1 2 3; do
    assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu${n}/online")" "1" "all onlines cpu${n}"
  done
  [ ! -e "${CPUSYS}/cpu4" ] || { echo "FAIL: all wrote cpu4" >&2; exit 1; }
  printf '7\n' > "${CPUSYS}/cpu3/online"
  set_online_threads default 0
  assert_eq "$(tr -d '[:space:]' < "${CPUSYS}/cpu3/online")" "7" "default does not write"
)

echo "cpu clock checks passed"
