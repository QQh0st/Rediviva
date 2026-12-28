#!/bin/bash
# Host check for the per-system GPU clock. No firmware image is built.
# Fake sysfs stands in for the H700 GPU devfreq directory.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO="$(cd "${ROOT}/../../../.." && pwd)"
RUNEMU="${ROOT}/sources/scripts/runemu.sh"
GPU="${ROOT}/sources/scripts/gpu-clock.sh"
CPU="${ROOT}/sources/scripts/cpu-clock.sh"
LAUNCH_ENV="${ROOT}/sources/scripts/launch-env.sh"
FUNCTIONS="${ROOT}/profile.d/001-functions"
TEMPLATE="${ROOT}/config/system/configs/system.cfg"
OVERCLOCK="${REPO}/projects/Rediviva/packages/hardware/quirks/platforms/H700/bin/gpu_overclock"
BOOT_OC="${REPO}/projects/Rediviva/packages/hardware/quirks/platforms/H700/400-set_gpu_overclock"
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

bash -n "${GPU}"
bash -n "${RUNEMU}"
bash -n "${LAUNCH_ENV}"
bash -n "${FUNCTIONS}"
sh -n "${OVERCLOCK}"
sh -n "${BOOT_OC}"

if grep -vE '^[[:space:]]*#' "${GPU}" | grep -E 'turbomode|enable\.turbo-mode|cpu-clock|maxcpuclock'; then
  fail "gpu clock path uses the CPU turbo or cpu-clock controls"
fi
if grep -vE '^[[:space:]]*#' "${GPU}" | grep -q 'enable.gpu-overclock'; then
  fail "gpu-clock.sh writes the boot gpu-overclock setting"
fi
grep -q 'rediviva_gpu_restore' "${FUNCTIONS}" || fail "exit trap does not restore the gpu policy"
grep -q 'rediviva_gpu_launch' "${RUNEMU}" || fail "runemu does not apply the gpu clock"
grep -q 'rediviva_gpu_restore' "${RUNEMU}" || fail "runemu quit does not restore the gpu clock"
grep -q 'enable.gpu-overclock" "0"' "${BOOT_OC}" || fail "boot does not default enable.gpu-overclock to 0"
grep -q 'gpu_overclock ${GPU_OC_STATE}' "${BOOT_OC}" || fail "boot does not apply gpu_overclock"
grep -q 'n64.maxgpuclock=816' "${TEMPLATE}" || fail "system.cfg is missing the 816 MHz example"
grep -q 'psp.maxgpuclock=756' "${TEMPLATE}" || fail "system.cfg is missing the 756 MHz example"
grep -q 'dreamcast.maxgpuclock=648' "${TEMPLATE}" || fail "system.cfg is missing the 648 MHz example"
grep -q 'nes.maxgpuclock=600' "${TEMPLATE}" || fail "system.cfg is missing the 600 MHz example"
if grep -E '^[a-z0-9].*maxgpuclock=' "${TEMPLATE}"; then
  fail "system.cfg enables a per-system GPU clock by default"
fi

# shellcheck disable=SC1090
. "${GPU}"

assert_eq "$(rediviva_gpu_hz 600)" "600000000" "600 MHz maps to Hz"
assert_eq "$(rediviva_gpu_hz 648)" "648000000" "648 MHz maps to Hz"
assert_eq "$(rediviva_gpu_hz 756)" "756000000" "756 MHz maps to Hz"
assert_eq "$(rediviva_gpu_hz 816)" "816000000" "816 MHz maps to Hz"
assert_eq "$(rediviva_gpu_hz 0)" "600000000" "0 maps to 600 MHz"
assert_eq "$(rediviva_gpu_hz 700)" "" "unknown step is ignored"

seed_gpu() {
  local root="$1"
  local max="${2:-600000000}"
  rm -rf "${root}"
  mkdir -p "${root}"
  printf '%s\n' "${max}" > "${root}/max_freq"
  printf '420000000 456000000 504000000 552000000 600000000 648000000 756000000 816000000\n' > "${root}/available_frequencies"
}

seed_cpu() {
  local root="$1"
  rm -rf "${root}"
  mkdir -p "${root}/policy0"
  printf 'schedutil\n' > "${root}/policy0/scaling_governor"
  printf '1416000\n' > "${root}/policy0/scaling_max_freq"
  printf 'ondemand performance powersave schedutil\n' > "${root}/policy0/scaling_available_governors"
}

readf() {
  tr -d '[:space:]' < "$1"
}

STUB="${WORK}/retroarch"
cat > "${STUB}" << 'EOF'
#!/bin/bash
{
  printf 'gpumax=%s\n' "$(cat "${REDIVIVA_GPU_FREQ}/max_freq")"
  printf 'cpumax=%s\n' "$(cat "${REDIVIVA_CPUFREQ_ROOT}/policy0/scaling_max_freq")"
} > "${STUB_GPU}"
exit 0
EOF
chmod +x "${STUB}"

SETTINGS="${WORK}/settings"
export SETTINGS
set_setting() {
  printf '%s=%s\n' "$1" "$2" >> "${SETTINGS}"
}
export -f set_setting

# gpu_overclock is a child process. Drop nounset so the stub can run.
run_oc() {
  GPU_FREQ="${GPUDIR}" bash +u +e "${OVERCLOCK}" "$@"
}

# gpu_overclock CLI. Explicit steps do not persist the boot setting.
GPUDIR="${WORK}/cli-gpu"
seed_gpu "${GPUDIR}" 600000000
: > "${SETTINGS}"
run_oc disable
assert_eq "$(readf "${GPUDIR}/max_freq")" "600000000" "disable caps at 600 MHz"
grep -q 'enable.gpu-overclock=0' "${SETTINGS}" || fail "disable stores enable.gpu-overclock 0"

: > "${SETTINGS}"
run_oc enable
assert_eq "$(readf "${GPUDIR}/max_freq")" "816000000" "enable caps at 816 MHz"
grep -q 'enable.gpu-overclock=1' "${SETTINGS}" || fail "enable stores enable.gpu-overclock 1"

: > "${SETTINGS}"
run_oc 648
assert_eq "$(readf "${GPUDIR}/max_freq")" "648000000" "648 step"
if [ -s "${SETTINGS}" ]; then
  fail "explicit 648 wrote enable.gpu-overclock"
fi
run_oc 756
assert_eq "$(readf "${GPUDIR}/max_freq")" "756000000" "756 step"
run_oc 816
assert_eq "$(readf "${GPUDIR}/max_freq")" "816000000" "816 step"
run_oc 600
assert_eq "$(readf "${GPUDIR}/max_freq")" "600000000" "600 step"

set +e
run_oc 700 >"${WORK}/bad.out" 2>"${WORK}/bad.err"
bad_rc=$?
run_oc >"${WORK}/none.out" 2>"${WORK}/none.err"
none_rc=$?
set -e
[ "${bad_rc}" -ne 0 ] || fail "invalid step exited 0"
[ "${none_rc}" -ne 0 ] || fail "missing argument exited 0"
grep -q 'usage: gpu_overclock disable|enable|600|648|756|816' "${WORK}/bad.err" || fail "invalid step did not print usage"
grep -q 'usage: gpu_overclock disable|enable|600|648|756|816' "${WORK}/none.err" || fail "missing argument did not print usage"
assert_eq "$(readf "${GPUDIR}/max_freq")" "600000000" "invalid step left the cap"

cp "${TEMPLATE}" "${WORK}/base.cfg"
printf '%s\n' 'system.cpugovernor=schedutil' >> "${WORK}/base.cfg"
cp "${WORK}/base.cfg" "${WORK}/n64-816.cfg"
printf '%s\n' 'n64.maxgpuclock=816' >> "${WORK}/n64-816.cfg"
cp "${WORK}/base.cfg" "${WORK}/psp-756.cfg"
printf '%s\n' 'psp.maxgpuclock=756' >> "${WORK}/psp-756.cfg"
cp "${WORK}/base.cfg" "${WORK}/dc-648.cfg"
printf '%s\n' 'dreamcast.maxgpuclock=648' >> "${WORK}/dc-648.cfg"
cp "${WORK}/base.cfg" "${WORK}/nes-600.cfg"
printf '%s\n' 'nes.maxgpuclock=600' >> "${WORK}/nes-600.cfg"
cp "${WORK}/base.cfg" "${WORK}/n64-cpu-only.cfg"

N64_ROM="${WORK}/roms/Game.z64"
PSP_ROM="${WORK}/roms/Game.iso"
DC_ROM="${WORK}/roms/Game.cdi"
NES_ROM="${WORK}/roms/Game.nes"
mkdir -p "${WORK}/roms" "${WORK}/bezels"
: > "${N64_ROM}"
: > "${PSP_ROM}"
: > "${DC_ROM}"
: > "${NES_ROM}"

run_emu() {
  local platform="$1"
  local rom="$2"
  local cfg="$3"
  local gpu="$4"
  local cpu="$5"
  local state="$6"
  local label="$7"
  local dir="${WORK}/emu-${label}"
  mkdir -p "${dir}"
  cp "${RACFG}" "${dir}/retroarch.cfg"
  rm -f /tmp/.retroarch.cfg
  set +e
  J_CONF="${cfg}" \
    UI_SERVICE="sway.service onion-launcher.service" \
    QUIRK_DEVICE="dry-run" \
    RETROARCH_PATH="${dir}" \
    RETROARCH_BIN="${STUB}" \
    REDIVIVA_LOG_DIR="${dir}" \
    REDIVIVA_CPUFREQ_ROOT="${cpu}" \
    REDIVIVA_CPU_STATE_FILE="${WORK}/cpu-state-${label}" \
    REDIVIVA_GPU_FREQ="${gpu}" \
    GPU_FREQ="${gpu}" \
    REDIVIVA_GPU_STATE_FILE="${state}" \
    ROMS_DIR="${WORK}/roms" \
    BEZEL_DIR="${WORK}/bezels" \
    STUB_GPU="${dir}/during.txt" \
    bash "${RUNEMU}" "${rom}" "-P${platform}" "--core=nestopia" --emulator=retroarch \
      >"${dir}/stdout.txt" 2>"${dir}/stderr.txt"
  local rc=$?
  set -e
  if [ "${rc}" -ne 0 ]; then
    echo "--- stdout ---" >&2
    cat "${dir}/stdout.txt" >&2
    echo "--- stderr ---" >&2
    cat "${dir}/stderr.txt" >&2
    fail "${label} runemu exited ${rc}"
  fi
  if [ ! -f "${dir}/during.txt" ]; then
    echo "--- stderr ---" >&2
    cat "${dir}/stderr.txt" >&2
    fail "${label} emulator did not run"
  fi
  printf '%s\n' "${dir}"
}

during() {
  local dir="$1"
  local key="$2"
  awk -F= -v key="${key}" '$1 == key { print $2; exit }' "${dir}/during.txt"
}

expect_gpu_restored() {
  local gpu="$1"
  local state="$2"
  local want="$3"
  local label="$4"
  assert_eq "$(readf "${gpu}/max_freq")" "${want}" "${label} gpu max restored"
  if [ -f "${state}" ]; then
    fail "${label} left a gpu snapshot behind"
  fi
}

# Default: every system stays at the boot 600 MHz cap.
for pair in "nes ${NES_ROM}" "n64 ${N64_ROM}" "psp ${PSP_ROM}" "dreamcast ${DC_ROM}"; do
  set -- ${pair}
  platform="$1"
  rom="$2"
  GPUDIR="${WORK}/gpu-default-${platform}"
  CPUDIR="${WORK}/cpu-default-${platform}"
  STATE="${WORK}/gpu-state-default-${platform}"
  seed_gpu "${GPUDIR}" 600000000
  seed_cpu "${CPUDIR}"
  ran="$(run_emu "${platform}" "${rom}" "${WORK}/base.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" "default-${platform}")"
  assert_eq "$(during "${ran}" gpumax)" "600000000" "${platform} default gpu stays 600 MHz"
  expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "${platform} default"
done

# n64 CPU boost default must not raise the GPU.
GPUDIR="${WORK}/gpu-n64-cpu"
CPUDIR="${WORK}/cpu-n64-cpu"
STATE="${WORK}/gpu-state-n64-cpu"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
printf '0\n' > "${CPUDIR}/boost"
printf '0\n' > "${CPUDIR}/policy0/boost"
printf '1416000 1800000\n' > "${CPUDIR}/policy0/scaling_boost_frequencies"
n64cpu="$(run_emu n64 "${N64_ROM}" "${WORK}/n64-cpu-only.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" n64-cpu)"
assert_eq "$(during "${n64cpu}" gpumax)" "600000000" "n64 cpu boost leaves gpu at 600 MHz"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "n64 cpu boost"

# Per-system overrides.
GPUDIR="${WORK}/gpu-816"
CPUDIR="${WORK}/cpu-816"
STATE="${WORK}/gpu-state-816"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
over816="$(run_emu n64 "${N64_ROM}" "${WORK}/n64-816.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" over816)"
assert_eq "$(during "${over816}" gpumax)" "816000000" "n64.maxgpuclock=816"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "n64 816"

GPUDIR="${WORK}/gpu-756"
CPUDIR="${WORK}/cpu-756"
STATE="${WORK}/gpu-state-756"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
over756="$(run_emu psp "${PSP_ROM}" "${WORK}/psp-756.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" over756)"
assert_eq "$(during "${over756}" gpumax)" "756000000" "psp.maxgpuclock=756"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "psp 756"

GPUDIR="${WORK}/gpu-648"
CPUDIR="${WORK}/cpu-648"
STATE="${WORK}/gpu-state-648"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
over648="$(run_emu dreamcast "${DC_ROM}" "${WORK}/dc-648.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" over648)"
assert_eq "$(during "${over648}" gpumax)" "648000000" "dreamcast.maxgpuclock=648"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "dreamcast 648"

# Explicit 600 keeps the boot cap.
GPUDIR="${WORK}/gpu-600"
CPUDIR="${WORK}/cpu-600"
STATE="${WORK}/gpu-state-600"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
over600="$(run_emu nes "${NES_ROM}" "${WORK}/nes-600.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" over600)"
assert_eq "$(during "${over600}" gpumax)" "600000000" "nes.maxgpuclock=600"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "nes 600"

# A leftover snapshot from a killed game is restored before the next launch.
GPUDIR="${WORK}/gpu-next"
CPUDIR="${WORK}/cpu-next"
STATE="${WORK}/gpu-state-next"
seed_gpu "${GPUDIR}" 600000000
seed_cpu "${CPUDIR}"
export REDIVIVA_GPU_FREQ="${GPUDIR}"
export REDIVIVA_GPU_STATE_FILE="${STATE}"
rediviva_gpu_save
printf '816000000\n' > "${GPUDIR}/max_freq"
unset REDIVIVA_GPU_FREQ REDIVIVA_GPU_STATE_FILE
next="$(run_emu nes "${NES_ROM}" "${WORK}/base.cfg" "${GPUDIR}" "${CPUDIR}" "${STATE}" next)"
assert_eq "$(during "${next}" gpumax)" "600000000" "next launch clears the stuck gpu cap"
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "next launch"

# Direct restore command.
GPUDIR="${WORK}/gpu-restore"
STATE="${WORK}/gpu-state-restore"
seed_gpu "${GPUDIR}" 600000000
export REDIVIVA_GPU_FREQ="${GPUDIR}"
export REDIVIVA_GPU_STATE_FILE="${STATE}"
rediviva_gpu_save
printf '756000000\n' > "${GPUDIR}/max_freq"
bash "${GPU}" restore
unset REDIVIVA_GPU_FREQ REDIVIVA_GPU_STATE_FILE
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "restore command"

# The exit trap restores the GPU cap. SIGKILL cannot, which is why the
# snapshot survives for the next launch.
GPUDIR="${WORK}/gpu-trap"
STATE="${WORK}/gpu-state-trap"
seed_gpu "${GPUDIR}" 600000000
export REDIVIVA_GPU_FREQ="${GPUDIR}"
export REDIVIVA_GPU_STATE_FILE="${STATE}"
rediviva_gpu_save
printf '816000000\n' > "${GPUDIR}/max_freq"
bash -c '
  set -euo pipefail
  . "'"${GPU}"'"
  . "'"${FUNCTIONS}"'"
  rediviva_exit_trap
' >"${WORK}/trap.out" 2>"${WORK}/trap.err" || true
unset REDIVIVA_GPU_FREQ REDIVIVA_GPU_STATE_FILE
expect_gpu_restored "${GPUDIR}" "${STATE}" "600000000" "exit trap"

echo "gpu clock checks passed"
