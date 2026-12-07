#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check for the BFQ udev rule. No firmware image is built.
# The rule must select whole mmc disks and leave partitions and the
# mmcblk driver objects alone. BFQ stays the scheduler.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RULE="${ROOT}/udev.d/10-bfq-sched.rules"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

[ -f "${RULE}" ] || fail "bfq rule is missing"

# One assignment line. Comments do not count.
rule_line="$(grep -v '^[[:space:]]*#' "${RULE}" | grep -v '^[[:space:]]*$' | head -n 1)"
[ -n "${rule_line}" ] || fail "bfq rule has no match line"

kernel="$(printf '%s\n' "${rule_line}" | sed -n 's/.*KERNEL=="\([^"]*\)".*/\1/p')"
subsystem="$(printf '%s\n' "${rule_line}" | sed -n 's/.*SUBSYSTEM=="\([^"]*\)".*/\1/p')"
devtype="$(printf '%s\n' "${rule_line}" | sed -n 's/.*ENV{DEVTYPE}=="\([^"]*\)".*/\1/p')"
sched="$(printf '%s\n' "${rule_line}" | sed -n 's/.*ATTR{queue\/scheduler}="\([^"]*\)".*/\1/p')"

[ "${kernel}" = 'mmcblk[0-9]*' ] || fail "kernel match is [${kernel}]"
[ "${subsystem}" = "block" ] || fail "subsystem match is [${subsystem}]"
[ "${devtype}" = "disk" ] || fail "devtype match is [${devtype}]"
[ "${sched}" = "bfq" ] || fail "scheduler is [${sched}]"
printf '%s\n' "${rule_line}" | grep -q 'ACTION=="add|change"' \
  || fail "rule does not run on add and change"
if printf '%s\n' "${rule_line}" | grep -q 'mmcbl\*'; then
  fail "rule still uses the broad mmcbl* match"
fi

# Bash [[ ]] uses the same glob as this rule's KERNEL match.
matches() {
  local name="$1"
  local sub="$2"
  local dev="$3"
  [[ "${name}" == ${kernel} ]] || return 1
  [[ "${sub}" == ${subsystem} ]] || return 1
  [[ "${dev}" == ${devtype} ]] || return 1
  return 0
}

expect_match() {
  if ! matches "$1" "$2" "$3"; then
    fail "$1 ($2/${3:-none}) was not selected"
  fi
}

expect_skip() {
  if matches "$1" "$2" "$3"; then
    fail "$1 ($2/${3:-none}) was selected"
  fi
}

# Whole disks, including the boot and rpmb areas. Those are disks and
# already take BFQ. Partitions and the mmc host objects do not.
expect_match mmcblk0 block disk
expect_match mmcblk1 block disk
expect_match mmcblk0boot0 block disk
expect_match mmcblk0rpmb block disk
expect_skip mmcblk0p1 block partition
expect_skip mmcblk1p2 block partition
expect_skip mmcblk0 mmc ""
expect_skip mmc0 mmc ""
expect_skip mmcblk0 block ""
expect_skip sda block disk
expect_skip mmcblk block disk

echo "bfq udev rule checks ok"
