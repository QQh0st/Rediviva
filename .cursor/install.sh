#!/usr/bin/env bash
# Install the Ubuntu packages Rediviva host checks need on a cloud agent VM.
# Safe to run again: apt-get install leaves packages that are already present.
set -euo pipefail

# apt must not stop for a prompt. Cloud agent installs are non-interactive.
export DEBIAN_FRONTEND=noninteractive

# The default cloud image runs as ubuntu, which can sudo. Root can call apt
# directly.
apt_get() {
  if [ "$(id -u)" -eq 0 ]; then
    apt-get "$@"
  else
    sudo apt-get "$@"
  fi
}

apt_get update
apt_get install -y --no-install-recommends \
  ca-certificates \
  curl \
  ffmpeg \
  gcc \
  git \
  libc6-dev \
  libsdl2-dev \
  libsdl2-image-dev \
  libsdl2-ttf-dev \
  make \
  mtools \
  pkg-config \
  python3 \
  python3-numpy \
  python3-pil

# Drop the downloaded package lists. The next run of this script updates them.
if [ "$(id -u)" -eq 0 ]; then
  rm -rf /var/lib/apt/lists/*
else
  sudo rm -rf /var/lib/apt/lists/*
fi
