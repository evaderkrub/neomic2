#!/usr/bin/env bash
set -euo pipefail
source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
app="$HOME/buildfiles/$(basename "$source_dir")/release/portable/neomic2/neomic2"
if [[ ! -x "$app" ]]; then
  echo "Build MIC 2 Studio first: $source_dir/build.sh" >&2
  exit 1
fi
exec "$app" "$@"
