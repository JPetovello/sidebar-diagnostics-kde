#!/usr/bin/env bash
# This script intentionally only READS system information.
set -euo pipefail

if [[ "$(hostname -s)" != "SubaruWRX" ]]; then
  printf 'Refusing: expected WReX (hostname SubaruWRX), got %s\n' "$(hostname -s)" >&2
  exit 2
fi

printf '=== WReX / SubaruWRX — READ-ONLY SIDEBAR PREFLIGHT ===\n'
printf 'OS: '; . /etc/os-release; printf '%s\n' "$PRETTY_NAME"
printf 'Session: %s; Desktop: %s; Wayland display: %s\n' "${XDG_SESSION_TYPE:-unknown}" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-none}"
printf 'Kernel: '; uname -r
printf '\n-- Build tool availability --\n'
for tool in cmake ninja c++ pkg-config; do
  command -v "$tool" || true
done
printf '\n-- Installed Qt development components (read-only) --\n'
for component in Qt6Core Qt6Gui Qt6Qml Qt6Quick Qt6QuickControls2 Qt6Network Qt6Test; do
  if command -v pkg-config >/dev/null 2>&1; then
    printf '%-22s ' "$component"
    pkg-config --modversion "$component" 2>/dev/null || printf '%s\n' 'not detected via pkg-config'
  fi
done
printf '\n-- LayerShellQt CMake package candidates --\n'
if command -v dpkg-query >/dev/null 2>&1; then
  dpkg-query -W -f='${binary:Package} ${Version}\n' '*layershellqt*' '*layer-shell-qt*' '*kf6*kirigami*' 2>/dev/null || true
fi
printf '\n-- Hardware read interfaces (existence only) --\n'
for p in /proc/stat /proc/meminfo /proc/net/dev /sys/class/drm /sys/class/hwmon; do
  [[ -r "$p" ]] && printf 'readable: %s\n' "$p" || printf 'not readable: %s\n' "$p"
done
for p in /sys/class/drm/card*/device/gpu_busy_percent; do
  [[ -e "$p" ]] && printf 'GPU busy metric available: %s\n' "$p"
done
printf '\nNo packages installed; no files changed.\n'
