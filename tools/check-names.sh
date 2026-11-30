#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fail when a tracked file or path still uses the old distro name, unless
# that hit is a Keep entry listed in tools/check-names.allow.
#
# Run from the repo root, or from anywhere:
#   bash tools/check-names.sh
#
# Exit 0 when every hit matches an allowlist pattern.
# Exit 1 and print path:line for a content hit, or path for a path-name hit.
#
# The search is the tracked tree only (git ls-files). It does not read git
# history. This script and tools/check-names.allow are not scanned: they
# hold the search and the Keep patterns, so the old spelling is in them
# on purpose.
#
# Allowlist lines:
#   blank lines and lines whose first non-space character is # are comments
#   any other line is a POSIX extended regular expression, then optional
#   " # " and a short reason
# A hit is allowed when any pattern matches the content line or the
# repo-relative path.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ALLOW="${ROOT}/tools/check-names.allow"
cd "${ROOT}"

if [ ! -f "${ALLOW}" ]; then
  echo "missing tools/check-names.allow" >&2
  exit 1
fi

patterns=()
while IFS= read -r line || [ -n "${line}" ]; do
  case "${line}" in
    ""|"#"*) continue ;;
  esac
  # Drop a trailing " # reason". The pattern itself has no space-hash-space.
  pat="${line%% # *}"
  # Trim trailing spaces left when a comment was removed.
  while [ "${pat}" != "${pat% }" ]; do
    pat="${pat% }"
  done
  [ -n "${pat}" ] || continue
  patterns+=("${pat}")
done < "${ALLOW}"

if [ "${#patterns[@]}" -eq 0 ]; then
  echo "tools/check-names.allow has no patterns" >&2
  exit 1
fi

allowed() {
  local text="$1"
  local pat
  for pat in "${patterns[@]}"; do
    if printf '%s\n' "${text}" | grep -E -q -e "${pat}"; then
      return 0
    fi
  done
  return 1
}

fail=0

# Content hits. -I skips binary files. -i covers every casing.
while IFS= read -r hit; do
  [ -n "${hit}" ] || continue
  path="${hit%%:*}"
  rest="${hit#*:}"
  # path:line:text, and the text may contain colons.
  lineno="${rest%%:*}"
  text="${rest#*:}"
  case "${path}" in
    tools/check-names.sh|tools/check-names.allow) continue ;;
  esac
  if allowed "${text}" || allowed "${path}"; then
    continue
  fi
  printf '%s:%s\n' "${path}" "${lineno}"
  fail=1
done < <(git grep -n -I -i -E -e 'rocknix|rocknx' -- . || true)

# Path-name hits. A directory shows up through the files under it.
while IFS= read -r path; do
  [ -n "${path}" ] || continue
  case "${path}" in
    tools/check-names.sh|tools/check-names.allow) continue ;;
  esac
  if allowed "${path}"; then
    continue
  fi
  printf '%s\n' "${path}"
  fail=1
done < <(git ls-files | grep -E -i -e 'rocknix|rocknx' || true)

exit "${fail}"
