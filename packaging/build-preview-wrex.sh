#!/usr/bin/env bash
# Build and inspect local packages only. No installation, sudo, updates or Git actions.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
expected="$HOME/development/sidebar-diagnostics-linux"
if [[ "$(hostname -s)" != "SubaruWRX" || "$root" != "$expected" || "$EUID" == 0 ]]; then
  echo 'STOP: Run as a normal user on WReX / SubaruWRX in the known project.' >&2
  exit 2
fi
umask 022
for executable in cmake ctest cpack dpkg-deb ninja python3; do
  command -v "$executable" >/dev/null || {
    printf 'STOP: Missing tool %s. Nothing was installed.\n' "$executable" >&2
    exit 2
  }
done
preview="$root/.runtime/package-preview-v034"
if [[ -e "$preview" || -L "$preview" ]]; then
  printf 'STOP: Preview directory already exists: %s\n' "$preview" >&2
  echo 'Nothing overwritten; review the previous output first.' >&2
  exit 2
fi
mkdir -p "$preview/build" "$preview/packages"
# Do not override the Qt/KDE desktop's existing user configuration.
cmake -S "$root" -B "$preview/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DBUILD_TESTING=ON \
  -DSIDEBAR_REQUIRE_LAYER_SHELL=ON \
  -DSIDEBAR_BUILD_PREVIEW_PACKAGES=ON
if [[ ! -f "$preview/build/CPackConfig.cmake" ]]; then
  echo 'STOP: This CMake configuration does not produce a DEB preview configuration.' >&2
  exit 1
fi
cmake --build "$preview/build" --parallel 4
ctest --test-dir "$preview/build" --output-on-failure
cpack --config "$preview/build/CPackConfig.cmake" -G DEB -B "$preview/packages"
shopt -s nullglob
debs=("$preview"/packages/*.deb)
if (( ${#debs[@]} != 1 )); then
  echo 'STOP: Expected one DEB package; inspect preview output.' >&2
  exit 1
fi
dpkg-deb --contents "${debs[0]}" > "$preview/deb-contents.txt"
dpkg-deb --field "${debs[0]}" > "$preview/deb-control.txt"
python3 "$root/packaging/validate-deb-payload.py" --preview "${debs[0]}"
for required in 'usr/bin/sidebar-diagnostics-kde' \
                'usr/share/applications/io.github.jpetovello.SidebarDiagnostics.desktop' \
                'usr/share/icons/hicolor/256x256/apps/io.github.jpetovello.SidebarDiagnostics.png'; do
  grep -Fq "$required" "$preview/deb-contents.txt" || {
    printf 'STOP: Missing package payload: %s\n' "$required" >&2
    exit 1
  }
done
if grep -Eq '(upgrade-from-v|/\.runtime/|/\.updates/|/build/|/scripts/)' "$preview/deb-contents.txt"; then
  echo 'STOP: Development content unexpectedly included in DEB' >&2
  exit 1
fi
printf '\n=== WReX: LOCAL PACKAGE PREVIEW GENERATED ===\n'
printf 'Folder: %s\n' "$preview"
printf 'DEB: %s\n' "${debs[0]}"
echo 'Read deb-control.txt and deb-contents.txt before installing.'
echo 'Do not publish: v0.0.34 licence is still pending.'
