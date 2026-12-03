#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
config=${1:-release}
if [[ $# -gt 1 || ( "$config" != release && "$config" != debug ) ]]; then
  echo "Usage: $0 [release|debug]" >&2
  exit 2
fi
if [[ $(uname -s) == Darwin ]]; then
  jobs=$(sysctl -n hw.ncpu)
else
  jobs=$(nproc)
fi
cmake --preset "$config-unix"
cmake --build --preset "$config-unix" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-${jobs}}"
if [[ $(uname -s) == Linux && -z ${DISPLAY:-} && -z ${WAYLAND_DISPLAY:-} ]]; then
  SDL_VIDEODRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_RENDER_DRIVER=software ctest --preset "$config-unix"
else
  ctest --preset "$config-unix"
fi
echo "Build and tests passed ($config)."
if [[ $config == release ]]; then echo "Launch: ./run.sh"; fi
