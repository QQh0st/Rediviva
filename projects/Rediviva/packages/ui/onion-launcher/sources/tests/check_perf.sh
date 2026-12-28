#!/bin/bash
# Host timings for a 3,000-ROM folder with a matching gamelist.xml.
# The unit tests already assert cache hits, mtime invalidation, and
# non-blocking cancel. This script prints the scan times for the PR notes.
set -e
cd "$(dirname "$0")/.."
./onion-launcher-tests >/tmp/onion-launcher-perf-tests.log
grep -E 'large_catalog|FAIL' /tmp/onion-launcher-perf-tests.log
