# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present ROCKNIX contributors

PKG_NAME="onion-launcher"
PKG_VERSION="1.0.0"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="local"
PKG_URL=""
PKG_DEPENDS_TARGET="toolchain SDL2 SDL2_image SDL2_ttf"
PKG_LONGDESC="Onion-style launcher for ROCKNIX."
PKG_TOOLCHAIN="make"

pre_make_target() {
  local recipe decoded
  if ! grep -q catalog_direct_launch src/catalog.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/launch-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "cc30bf237112ecb160e1917ab46e792cdd59f46f" ]; then
      echo "launcher patch hash ${decoded} is not cc30bf237112ecb160e1917ab46e792cdd59f46f" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "launch patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  if ! grep -q service_plan_toggle src/services.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/services-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "e604b232245db04ff7313bad14745078ce080da0" ]; then
      echo "services patch hash ${decoded} is not e604b232245db04ff7313bad14745078ce080da0" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "services patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  if ! grep -q catalog_display_name src/catalog.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/theme-list-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "47585684e9ab378e187affc0f1f978386e4cd8ea" ]; then
      echo "theme list patch hash ${decoded} is not 47585684e9ab378e187affc0f1f978386e4cd8ea" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "theme list patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  if ! grep -q unpack_ttc_face src/util.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/list-font-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "c09b08299a69fc6bedea1b865f690b16ac643eea" ]; then
      echo "list font patch hash ${decoded} is not c09b08299a69fc6bedea1b865f690b16ac643eea" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "list font patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  if ! grep -q catalog_tool_order src/catalog.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/menu-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "5e3a21b2ee2f9c00ceb434105608e51e55ee9395" ]; then
      echo "menu patch hash ${decoded} is not 5e3a21b2ee2f9c00ceb434105608e51e55ee9395" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "menu patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  if ! grep -q load_theme_bgm src/ui.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/bgm-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "fc4b863c85452a1a96272afff811f4e6c2147d46" ]; then
      echo "bgm patch hash ${decoded} is not fc4b863c85452a1a96272afff811f4e6c2147d46" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "bgm patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  recipe="$(mktemp)"
  cat ${PKG_DIR}/minimp3-h/*.b64 | base64 -d | gzip -dc > "${recipe}"
  decoded="$(git hash-object "${recipe}")"
  if [ "${decoded}" != "9fbd4d2cc50c06cc3e63dcafdd506dc6512b2103" ]; then
    echo "minimp3 hash ${decoded} is not 9fbd4d2cc50c06cc3e63dcafdd506dc6512b2103" >&2
    rm -f "${recipe}"
    exit 1
  fi
  cp "${recipe}" src/minimp3.h
  rm -f "${recipe}"
  if ! grep -q mp3dec_decode_frame src/ui.c 2>/dev/null; then
    recipe="$(mktemp)"
    cat ${PKG_DIR}/bgm-decode-fix/*.b64 | base64 -d > "${recipe}"
    decoded="$(git hash-object "${recipe}")"
    if [ "${decoded}" != "61a982272fd86059b88c1dc4ea20236823a95de6" ]; then
      echo "bgm decode patch hash ${decoded} is not 61a982272fd86059b88c1dc4ea20236823a95de6" >&2
      rm -f "${recipe}"
      exit 1
    fi
    if ! patch -p1 < "${recipe}"; then
      echo "bgm decode patch failed" >&2
      rm -f "${recipe}"
      exit 1
    fi
    rm -f "${recipe}"
  fi
  # The pinned patches own the Settings rows and the hint lines. Language
  # stays on the list, after Restart, with the same hint as Themes.
  awk '
    /add_item\(app, KIND_POWER, "Restart"/ && !item_done {
      print
      item_done = 1
      if (getline nextline) {
        if (nextline !~ /KIND_LANGUAGE, "Language"/)
          print "    add_item(app, KIND_LANGUAGE, \"Language\", -1, \"settings\");"
        print nextline
      }
      next
    }
    /else if \(app->view == VIEW_LANGUAGE\)/ { hint_done = 1 }
    /else if \(app->view == VIEW_NETINFO\)/ && !hint_done {
      print "        else if (app->view == VIEW_LANGUAGE)"
      print "            hints = \"A Apply    B Back\";"
      hint_done = 1
    }
    { print }
  ' src/ui.c > src/ui.c.language
  mv src/ui.c.language src/ui.c
  if ! grep -q 'KIND_LANGUAGE, "Language"' src/ui.c 2>/dev/null; then
    echo "language settings row was not added" >&2
    exit 1
  fi
  if ! grep -q 'app->view == VIEW_LANGUAGE)' src/ui.c 2>/dev/null; then
    echo "language hint was not added" >&2
    exit 1
  fi
}

makeinstall_target() {
  make install DESTDIR=${INSTALL} PREFIX=/usr
  mkdir -p ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/sources/start_onion.sh ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/sources/onion-set-language ${INSTALL}/usr/bin
  chmod 0755 ${INSTALL}/usr/bin/start_onion.sh ${INSTALL}/usr/bin/onion-set-language
}

post_install() {
  enable_service onion-launcher.service
}
