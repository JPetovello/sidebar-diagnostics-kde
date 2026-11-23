#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
expected="$HOME/development/sidebar-diagnostics-linux"
if [[ "$(hostname -s)" != "SubaruWRX" || "$root" != "$expected" ]]; then
  printf 'Refusing: requires WReX/SubaruWRX and exact project path %s\n' "$expected" >&2
  exit 2
fi
command -v cmake >/dev/null || { echo 'cmake is not installed; no changes made' >&2; exit 2; }
command -v ninja >/dev/null || { echo 'ninja is not installed; no changes made' >&2; exit 2; }
mkdir -p "$root/.runtime/cache" "$root/.runtime/tmp" "$root/.runtime/config" "$root/.runtime/data" "$root/.runtime/state"
export XDG_CACHE_HOME="$root/.runtime/cache"
export XDG_CONFIG_HOME="$root/.runtime/config"
export XDG_DATA_HOME="$root/.runtime/data"
export XDG_STATE_HOME="$root/.runtime/state"
export TMPDIR="$root/.runtime/tmp"
export CCACHE_DISABLE=1
cmake -S "$root" -B "$root/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$root/build" --parallel 4
ctest --test-dir "$root/build" --output-on-failure
printf '\nDevelopment binary: %s/build/sidebar-diagnostics-linux\n' "$root"
