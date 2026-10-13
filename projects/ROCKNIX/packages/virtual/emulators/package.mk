_emu_here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
_emu_recipe="$(mktemp)"
cat "${_emu_here}/emu-parts/"*.b64 | base64 -d > "${_emu_recipe}"
_emu_hash="$(git hash-object "${_emu_recipe}")"
if [ "${_emu_hash}" != "3e1247e5a9cf30c8d9f4b2cf6042528f2586c2e9" ]; then
  echo "emulator recipe hash ${_emu_hash} is not 3e1247e5a9cf30c8d9f4b2cf6042528f2586c2e9" >&2
  rm -f "${_emu_recipe}"
  exit 1
fi
source "${_emu_recipe}"
rm -f "${_emu_recipe}"
unset _emu_recipe _emu_hash _emu_here
