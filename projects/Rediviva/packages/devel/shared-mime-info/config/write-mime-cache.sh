#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Write mime.cache from the XML installed under DIR/packages.
#
# gdk-pixbuf asks shared-mime-info for the file type. The XML in packages/
# is not read at runtime. Without mime.cache a PNG is application/octet-stream
# and the loader reports that it could not recognize the format.
#
# update-mime-database is the host build of this package. The target binary
# cannot run during a cross build. The cache major/minor header is written
# in big endian, so a cache from the build host is valid on the H700.

set -euo pipefail

MIME_DIR=""
UPDATER=""

usage() {
    echo "Usage: write-mime-cache.sh --mime-dir DIR --updater BIN" >&2
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --mime-dir)
            MIME_DIR="${2:-}"
            shift 2
            ;;
        --updater)
            UPDATER="${2:-}"
            shift 2
            ;;
        *)
            usage
            ;;
    esac
done

if [ -z "${MIME_DIR}" ] || [ -z "${UPDATER}" ]; then
    usage
fi
if [ ! -d "${MIME_DIR}/packages" ]; then
    echo "shared-mime-info: ${MIME_DIR}/packages was not installed" >&2
    exit 1
fi
if [ ! -x "${UPDATER}" ]; then
    echo "shared-mime-info: host update-mime-database ${UPDATER} is not installed" >&2
    exit 1
fi

# The tool warns when DIR is outside XDG_DATA_DIRS. Point the search path
# at this tree so the warning is not a build error.
share_dir="$(dirname "${MIME_DIR}")"
XDG_DATA_DIRS="${share_dir}" XDG_DATA_HOME="${share_dir}" \
    "${UPDATER}" "${MIME_DIR}"

if [ ! -s "${MIME_DIR}/mime.cache" ]; then
    echo "shared-mime-info: ${MIME_DIR}/mime.cache was not written" >&2
    exit 1
fi
