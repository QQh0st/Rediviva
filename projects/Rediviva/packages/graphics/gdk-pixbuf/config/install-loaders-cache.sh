#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Write gdk-pixbuf's loaders.cache from the modules that were actually installed.
#
# Wayland builds pass -Dbuiltin_loaders=all. The loaders are linked into
# libgdk_pixbuf-2.0.so and the loaders/ directory is not installed.
# gdk-pixbuf-query-loaders only records loader .so files it can dlopen, so
# running it here (or on first boot) produces a cache with no image/png
# entry. gdk-pixbuf then reports that it could not recognize a PNG.
#
# The format blocks in loaders.cache are the catalog. A path is kept only
# when that file is installed. A built-in loader whose .so is absent is
# pointed at libgdk_pixbuf-2.0.so.0. The module name (png, jpeg, ...) is
# what selects the built-in vtable, so the library file is not dlopened.
# svg is in the catalog and is not built by this package, so it is omitted
# unless its .so is installed (the x11 case, if librsvg were added).
#
# x11 builds install the loader .so files. Those paths stay as they are in
# the catalog, moved under this pass's libdir. The arm compat build
# installs to /usr/lib32. The aarch64 build installs to /usr/lib. The
# catalog's /usr/lib prefix is rewritten to that libdir, so the arm
# cache is complete without a later 64-bit pass.
#
# Every quoted absolute path in the written cache must exist under the
# install root. A cache that names a missing loader fails the build.

set -euo pipefail

LIBDIR="/usr/lib"
INSTALL=""
STATIC=""
REWRITE_LIB32=""

usage() {
    echo "Usage: install-loaders-cache.sh --install ROOT --static FILE [--libdir /usr/lib]" >&2
    echo "       install-loaders-cache.sh --rewrite-lib32 ROOT" >&2
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --install)
            INSTALL="${2:-}"
            shift 2
            ;;
        --static)
            STATIC="${2:-}"
            shift 2
            ;;
        --libdir)
            LIBDIR="${2:-}"
            shift 2
            ;;
        --rewrite-lib32)
            REWRITE_LIB32="${2:-}"
            shift 2
            ;;
        *)
            usage
            ;;
    esac
done

# Built-in names compiled by -Dbuiltin_loaders=all for the loaders this
# package enables. svg is not one of them.
builtin_name() {
    case "$1" in
        ani|bmp|gif|icns|ico|jpeg|png|pnm|qtif|tga|tiff|xbm|xpm)
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

# Fail if a quoted absolute path in the cache is not present under root.
# Mime lines quote a type, not a path, so only a line that is one absolute
# path is checked.
check_cache() {
    local cache="$1"
    local root="$2"
    local line path on_disk
    local saw_png=0
    [ -f "${cache}" ] || {
        echo "gdk-pixbuf: ${cache} was not written" >&2
        return 1
    }
    while IFS= read -r line || [ -n "${line}" ]; do
        # A module path is the only line that is one quoted absolute path.
        if [[ ! "${line}" =~ ^\"(/[^\"]+)\"$ ]]; then
            continue
        fi
        path="${BASH_REMATCH[1]}"
        on_disk="${root}${path}"
        if [ ! -e "${on_disk}" ]; then
            echo "gdk-pixbuf: loaders.cache names ${path}, which is not installed" >&2
            return 1
        fi
    done < "${cache}"
    if grep -q '^"png" ' "${cache}"; then
        saw_png=1
    fi
    if [ "${saw_png}" -ne 1 ]; then
        echo "gdk-pixbuf: loaders.cache has no png loader" >&2
        return 1
    fi
    return 0
}

rewrite_lib32() {
    local root="$1"
    local cache tmp found=0
    if [ ! -d "${root}/usr/lib32" ]; then
        return 0
    fi
    while IFS= read -r cache; do
        [ -n "${cache}" ] || continue
        found=1
        tmp="${cache}.tmp"
        # The 32-bit tree was copied from an image whose compiled libdir
        # is /usr/lib. Point the copied cache at the files that landed in
        # /usr/lib32.
        sed 's#"/usr/lib/#"/usr/lib32/#g' "${cache}" > "${tmp}"
        mv "${tmp}" "${cache}"
        check_cache "${cache}" "${root}"
    done < <(find "${root}/usr/lib32" -type f -name loaders.cache | sort)
    return 0
}

if [ -n "${REWRITE_LIB32}" ]; then
    rewrite_lib32 "${REWRITE_LIB32}"
    exit 0
fi

if [ -z "${INSTALL}" ] || [ -z "${STATIC}" ]; then
    usage
fi
if [ ! -f "${STATIC}" ]; then
    echo "gdk-pixbuf: catalog ${STATIC} is missing" >&2
    exit 1
fi

LIBRARY="${LIBDIR}/libgdk_pixbuf-2.0.so.0"
if [ ! -e "${INSTALL}${LIBRARY}" ]; then
    echo "gdk-pixbuf: ${LIBRARY} is not installed" >&2
    exit 1
fi

DEST="${INSTALL}${LIBDIR}/gdk-pixbuf-2.0/2.10.0/loaders.cache"
mkdir -p "$(dirname "${DEST}")"

{
    echo "# GdkPixbuf Image Loader Modules file"
    echo "# Generated from the installed loaders. Do not copy the x11 catalog"
    echo "# over a build that compiled the loaders into ${LIBRARY}."
    echo "# LoaderDir = ${LIBDIR}/gdk-pixbuf-2.0/2.10.0/loaders"
    echo
} > "${DEST}"

block=""
path=""
name=""
in_mod=0

# The catalog records loader paths under /usr/lib. This pass may have
# installed them under /usr/lib32 instead.
relocate_path() {
    local path="$1"
    local catalog_libdir="/usr/lib"
    case "${path}" in
        "${catalog_libdir}/"*)
            printf '%s\n' "${LIBDIR}/${path#"${catalog_libdir}/"}"
            ;;
        *)
            printf '%s\n' "${path}"
            ;;
    esac
}

flush_module() {
    local newpath relocated
    if [ -z "${path}" ]; then
        return 0
    fi
    relocated="$(relocate_path "${path}")"
    if [ -e "${INSTALL}${relocated}" ]; then
        newpath="${relocated}"
    elif [ "${relocated}" != "${path}" ] && [ -e "${INSTALL}${path}" ]; then
        newpath="${path}"
    elif builtin_name "${name}"; then
        newpath="${LIBRARY}"
    else
        return 0
    fi
    # The first line of the block is the module path.
    printf '%s\n' "${block}" | sed "1s#.*#\"${newpath}\"#" >> "${DEST}"
    printf '\n' >> "${DEST}"
}

while IFS= read -r line || [ -n "${line}" ]; do
    case "${line}" in
        "")
            if [ "${in_mod}" -eq 1 ]; then
                flush_module
                in_mod=0
                block=""
                path=""
                name=""
            fi
            ;;
        \#*)
            ;;
        *)
            if [ "${in_mod}" -eq 0 ]; then
                in_mod=1
                path="$(printf '%s\n' "${line}" | sed -n 's/^"\(.*\)"$/\1/p')"
                block="${line}"
            else
                if [ -z "${name}" ]; then
                    name="$(printf '%s\n' "${line}" | sed -n 's/^"\([^"]*\)".*/\1/p')"
                fi
                block="${block}
${line}"
            fi
            ;;
    esac
done < "${STATIC}"
if [ "${in_mod}" -eq 1 ]; then
    flush_module
fi

check_cache "${DEST}" "${INSTALL}"
