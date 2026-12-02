#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Generate gdk-pixbuf loaders.cache from the loader modules this pass installed.
#
# gdk-pixbuf-query-loaders dlopens each libpixbufloader-*.so and writes one
# format block. Meson skips that step when cross-compiling, and the target
# binary cannot be executed on the build host. config/loaders.cache is
# query-loaders output for gdk-pixbuf 2.42. The blocks for every module the
# host copy of 2.42.10 can load match that file. This script keeps a block
# only when that .so is installed, and sets the path to the installed file.
#
# A cache entry is not a built-in loader. Pointing the png module at
# libgdk_pixbuf-2.0.so.0 does not make the library decode PNG. Non-x11
# builds pass -Dbuiltin_loaders=none, so png is libpixbufloader-png.so, and
# pass --require png so a pass that did not install it fails here.
#
# Every quoted absolute path in the written cache must be an installed
# libpixbufloader-*.so under this pass's libdir.

set -euo pipefail

LIBDIR=""
INSTALL=""
CATALOG=""
CHECK_ONLY=""
REQUIRE=()

usage() {
    echo "Usage: write-loaders-cache.sh --install ROOT --libdir DIR --catalog FILE [--require NAME]..." >&2
    echo "       write-loaders-cache.sh --check FILE --install ROOT [--require NAME]..." >&2
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --install)
            INSTALL="${2:-}"
            shift 2
            ;;
        --libdir)
            LIBDIR="${2:-}"
            shift 2
            ;;
        --catalog)
            CATALOG="${2:-}"
            shift 2
            ;;
        --require)
            REQUIRE+=("${2:-}")
            shift 2
            ;;
        --check)
            CHECK_ONLY="${2:-}"
            shift 2
            ;;
        *)
            usage
            ;;
    esac
done

if [ -z "${INSTALL}" ]; then
    usage
fi

# A module path is one quoted absolute path of an installed loader .so.
# Mime lines quote a type, not a path, so they are skipped.
is_loader_path() {
    case "$1" in
        */gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-*.so)
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

check_cache() {
    local cache="$1"
    local root="$2"
    local line path on_disk name
    local saw=0
    [ -f "${cache}" ] || {
        echo "gdk-pixbuf: ${cache} was not written" >&2
        return 1
    }
    while IFS= read -r line || [ -n "${line}" ]; do
        if [[ ! "${line}" =~ ^\"(/[^\"]+)\"$ ]]; then
            continue
        fi
        path="${BASH_REMATCH[1]}"
        saw=1
        if ! is_loader_path "${path}"; then
            echo "gdk-pixbuf: loaders.cache names ${path}, which is not a loader module" >&2
            return 1
        fi
        on_disk="${root}${path}"
        if [ ! -e "${on_disk}" ]; then
            echo "gdk-pixbuf: loaders.cache names ${path}, which is not installed" >&2
            return 1
        fi
    done < "${cache}"
    if [ "${saw}" -eq 0 ]; then
        echo "gdk-pixbuf: loaders.cache has no loader modules" >&2
        return 1
    fi
    if [ "${#REQUIRE[@]}" -gt 0 ]; then
        for name in "${REQUIRE[@]}"; do
            if ! grep -q "^\"${name}\" " "${cache}"; then
                echo "gdk-pixbuf: loaders.cache has no ${name} loader" >&2
                return 1
            fi
        done
    fi
    return 0
}

if [ -n "${CHECK_ONLY}" ]; then
    check_cache "${CHECK_ONLY}" "${INSTALL}"
    exit 0
fi

if [ -z "${LIBDIR}" ] || [ -z "${CATALOG}" ]; then
    usage
fi
if [ ! -f "${CATALOG}" ]; then
    echo "gdk-pixbuf: catalog ${CATALOG} is missing" >&2
    exit 1
fi

LOADERS_REL="${LIBDIR}/gdk-pixbuf-2.0/2.10.0/loaders"
LOADERS_DIR="${INSTALL}${LOADERS_REL}"
DEST="${INSTALL}${LIBDIR}/gdk-pixbuf-2.0/2.10.0/loaders.cache"

declare -A installed=()
if [ -d "${LOADERS_DIR}" ]; then
    shopt -s nullglob
    for so in "${LOADERS_DIR}"/libpixbufloader-*.so; do
        [ -e "${so}" ] || continue
        installed["$(basename "${so}")"]=1
    done
    shopt -u nullglob
fi
if [ "${#installed[@]}" -eq 0 ]; then
    echo "gdk-pixbuf: no loader modules installed under ${LOADERS_REL}" >&2
    exit 1
fi

if [ "${#REQUIRE[@]}" -gt 0 ]; then
    for name in "${REQUIRE[@]}"; do
        base="libpixbufloader-${name}.so"
        if [ -z "${installed[${base}]+x}" ]; then
            echo "gdk-pixbuf: ${LOADERS_REL}/${base} is not installed" >&2
            exit 1
        fi
    done
fi

mkdir -p "$(dirname "${DEST}")"
tmp="${DEST}.tmp"
{
    echo "# GdkPixbuf Image Loader Modules file"
    echo "# Generated from the loader modules installed under ${LOADERS_REL}."
    echo "# Format blocks are the query-loaders catalog for those modules."
    echo "# The target gdk-pixbuf-query-loaders binary is not run in a cross build."
    echo
} > "${tmp}"

declare -A emitted=()
path=""
rest=""
in_mod=0

flush_module() {
    local base device
    if [ -z "${path}" ]; then
        return 0
    fi
    base="$(basename "${path}")"
    if [ -z "${installed[${base}]+x}" ]; then
        return 0
    fi
    device="${LOADERS_REL}/${base}"
    emitted["${base}"]=1
    printf '"%s"\n' "${device}" >> "${tmp}"
    if [ -n "${rest}" ]; then
        printf '%s\n' "${rest}" >> "${tmp}"
    fi
    printf '\n' >> "${tmp}"
}

while IFS= read -r line || [ -n "${line}" ]; do
    case "${line}" in
        "")
            if [ "${in_mod}" -eq 1 ]; then
                flush_module
                in_mod=0
                path=""
                rest=""
            fi
            ;;
        \#*)
            if [ "${in_mod}" -eq 1 ]; then
                flush_module
                in_mod=0
                path=""
                rest=""
            fi
            ;;
        *)
            if [ "${in_mod}" -eq 0 ]; then
                in_mod=1
                path="$(printf '%s\n' "${line}" | sed -n 's/^"\(.*\)"$/\1/p')"
                rest=""
            elif [ -z "${rest}" ]; then
                rest="${line}"
            else
                rest="${rest}
${line}"
            fi
            ;;
    esac
done < "${CATALOG}"
if [ "${in_mod}" -eq 1 ]; then
    flush_module
fi

for base in "${!installed[@]}"; do
    if [ -z "${emitted[${base}]+x}" ]; then
        echo "gdk-pixbuf: ${base} is installed and has no catalog block" >&2
        rm -f "${tmp}"
        exit 1
    fi
done

mv "${tmp}" "${DEST}"
check_cache "${DEST}" "${INSTALL}"
