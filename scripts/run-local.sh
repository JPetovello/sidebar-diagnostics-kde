#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
expected="$HOME/development/sidebar-diagnostics-linux"
if [[ "$(hostname -s)" != "SubaruWRX" || "$root" != "$expected" ]]; then
  printf 'Refusing: requires WReX/SubaruWRX and exact project path %s\n' "$expected" >&2
  exit 2
fi
[[ -x "$root/build/sidebar-diagnostics-kde" ]] || {
  printf 'No development binary found; first run scripts/build-local.sh\n' >&2
  exit 2
}
mkdir -p "$root/.runtime/cache" "$root/.runtime/tmp" "$root/.runtime/config" "$root/.runtime/data" "$root/.runtime/state"
export XDG_CACHE_HOME="$root/.runtime/cache"
export XDG_CONFIG_HOME="$root/.runtime/config"
export XDG_DATA_HOME="$root/.runtime/data"
export XDG_STATE_HOME="$root/.runtime/state"
export TMPDIR="$root/.runtime/tmp"
export QML_DISABLE_DISK_CACHE=1
export SIDEBAR_DIAGNOSTICS_DEV_RUNTIME=1
export CCACHE_DISABLE=1
exec "$root/build/sidebar-diagnostics-kde" "$@"
