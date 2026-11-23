#!/usr/bin/env bash
# Read-only audit of distro LayerShellQt development availability.
set -euo pipefail
[[ "$(hostname -s)" == "SubaruWRX" ]] || { echo "Wrong host; expected SubaruWRX" >&2; exit 2; }
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
[[ "$root" == "$HOME/development/sidebar-diagnostics-linux" ]] || { echo "Wrong project path" >&2; exit 2; }
echo '=== WReX LayerShellQt development preflight (READ-ONLY) ==='
if command -v dpkg-query >/dev/null; then
  dpkg-query -W -f='${binary:Package} ${Version} ${Status}\n' 'liblayershellqtinterface*' 'layer-shell-qt' 2>/dev/null || true
fi
if command -v apt-cache >/dev/null; then
  apt-cache policy liblayershellqtinterface-dev | head -20
fi
for base in /usr/lib/x86_64-linux-gnu/cmake/LayerShellQt /usr/lib/cmake/LayerShellQt /usr/share/cmake/LayerShellQt; do
  [[ -f "$base/LayerShellQtConfig.cmake" ]] && printf 'CMake configuration: %s\n' "$base/LayerShellQtConfig.cmake"
done
if [[ -f /usr/include/LayerShellQt/Window ]]; then
  echo 'Development headers: present'
else
  echo 'Development headers: not found at the standard /usr/include/LayerShellQt/Window path'
fi
echo 'No packages installed and no system changes made.'
