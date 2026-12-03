#!/usr/bin/env bash
# Debian/Ubuntu development dependencies and desktop hardware permissions.
set -euo pipefail
if [[ $EUID -ne 0 ]]; then
  echo "Run this script with sudo: sudo ./tools/linux/setup.sh" >&2
  exit 1
fi
script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
apt-get update
apt-get install -y build-essential cmake ninja-build pkg-config \
  libsndfile1-dev libftdi1-dev libasound2-dev libpulse-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
  libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev \
  libwayland-dev libdecor-0-dev wayland-protocols libegl1-mesa-dev
install -m 644 "$script_dir/70-neomic2.rules" /etc/udev/rules.d/70-neomic2.rules
udevadm control --reload-rules
udevadm trigger --action=change --subsystem-match=usb --attr-match=idVendor=093c --attr-match=idProduct=0601
udevadm trigger --action=change --subsystem-match=tty --sysname-match='ttyACM*'
echo "Setup complete. Reconnect the MIC 2 if GPS access is still unavailable."
