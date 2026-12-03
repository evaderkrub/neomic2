#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
config=${1:-release}
if [[ $# -gt 1 || ( "$config" != release && "$config" != debug ) ]]; then
  echo "Usage: $0 [release|debug]" >&2
  exit 2
fi
cmake --preset "$config-unix"
cmake --build --preset "$config-unix" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"
if [[ -z ${DISPLAY:-} && -z ${WAYLAND_DISPLAY:-} ]]; then
  SDL_VIDEODRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_RENDER_DRIVER=software ctest --preset "$config-unix"
else
  ctest --preset "$config-unix"
fi
echo "Launch: $HOME/buildfiles/$(basename "$PWD")/$config/portable/neomic2/neomic2"
