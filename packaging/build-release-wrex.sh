#!/usr/bin/env bash
# Local release candidate: build, test and stage DEB/source only.
# Never installs, runs apt/sudo, publishes to GitHub or edits KDE settings.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
expected="$HOME/development/sidebar-diagnostics-linux"
if [[ "$(hostname -s)" != 'SubaruWRX' || "$root" != "$expected" || "$EUID" == 0 ]]; then
  echo 'STOP: Run as a normal user on WReX / SubaruWRX in the known project.' >&2
  exit 2
fi
for executable in cmake ctest cpack dpkg-deb ninja python3 sha256sum; do
  command -v "$executable" >/dev/null || {
    printf 'STOP: Missing required tool: %s\n' "$executable" >&2
    exit 2
  }
done
version="$(python3 "$root/packaging/make-source-archive.py" --version "$root")"
preview="$root/.runtime/release-candidate-v${version//./}"
[[ ! -L "$preview" ]] || { echo 'STOP: Refusing symlink build directory.' >&2; exit 2; }
mkdir -p "$preview"
cmake -S "$root" -B "$preview/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DBUILD_TESTING=ON \
  -DSIDEBAR_REQUIRE_LAYER_SHELL=ON \
  -DSIDEBAR_BUILD_RELEASE_PACKAGES=ON \
  -DSIDEBAR_MAINTAINER_EMAIL="${SIDEBAR_MAINTAINER_EMAIL:-}"
cmake --build "$preview/build" --parallel 4
ctest --test-dir "$preview/build" --output-on-failure --no-tests=error
mkdir -p "$preview/packages"
cpack --config "$preview/build/CPackConfig.cmake" -G DEB -B "$preview/packages"
shopt -s nullglob
debs=("$preview"/packages/*"$version"*.deb)
if (( ${#debs[@]} != 1 )); then
  echo "STOP: Expected one $version DEB package." >&2; exit 1
fi
dpkg-deb --contents "${debs[0]}" > "$preview/deb-contents.txt"
dpkg-deb --field "${debs[0]}" > "$preview/deb-control.txt"
[[ "$(dpkg-deb -f "${debs[0]}" Version)" == "$version" ]] || {
  echo 'STOP: DEB version differs from CMake project version.' >&2; exit 1;
}
maintainer="$(dpkg-deb -f "${debs[0]}" Maintainer)"
if ! [[ "$maintainer" =~ ^Jeff\ Petovello\ \<[^[:space:]\<\>@]+@[^[:space:]\<\>@]+\.[^[:space:]\<\>@]+\>$ ]]; then
  echo 'STOP: Missing or invalid DEB maintainer contact.' >&2; exit 1
fi
if [[ -n "${SIDEBAR_MAINTAINER_EMAIL:-}" && "$maintainer" != "Jeff Petovello <$SIDEBAR_MAINTAINER_EMAIL>" ]]; then
  echo 'STOP: DEB maintainer differs from requested override.' >&2; exit 1
fi
(cd "$preview/packages" && sha256sum -c -- "$(basename "${debs[0]}").sha256")
for dep in 'layer-shell-qt' 'qt6-wayland' 'liblayershellqtinterface6'; do
  if ! dpkg-deb --field "${debs[0]}" Depends | grep -Eq "(^|[,[:space:]])${dep}([,[:space:]\(]|$)"; then
    printf 'STOP: Missing required DEB dependency: %s\n' "$dep" >&2
    exit 1
  fi
done
# The explicit unversioned duplicate has been removed. ELF scanning must
# provide exactly one versioned dependency on the interface library.
python3 - "${debs[0]}" <<'PY_DEPS'
import re, subprocess, sys
raw = subprocess.check_output(['dpkg-deb', '-f', sys.argv[1], 'Depends'], text=True)
entries = [x.strip() for x in raw.split(',') if re.match(r'^\s*liblayershellqtinterface6(?:\s|$)', x)]
if len(entries) != 1 or not re.fullmatch(r'liblayershellqtinterface6\s*\(>=\s*[^)]+\)', entries[0]):
    raise SystemExit('STOP: expected exactly one versioned LayerShellQt interface dependency')
PY_DEPS
for required in 'usr/bin/sidebar-diagnostics-kde'  \
                'usr/share/applications/io.github.jpetovello.SidebarDiagnostics.desktop' \
                'usr/share/licenses/sidebar-diagnostics-kde/LICENSE' \
                'usr/share/doc/sidebar-diagnostics-kde/copyright'; do
  grep -Fq "$required" "$preview/deb-contents.txt" || {
    printf 'STOP: Missing package payload: %s\n' "$required" >&2
    exit 1
  }
done
if grep -Eq '(upgrade-from-v|/\.runtime/|/\.updates/|/build/|/scripts/|PREVIEW-NOTICE)' "$preview/deb-contents.txt"; then
  echo 'STOP: Development content in release package.' >&2; exit 1
fi
python3 "$root/packaging/make-source-archive.py" "$root" "$preview/packages"
printf '\n=== WReX RELEASE CANDIDATE BUILT; NOT INSTALLED OR PUBLISHED ===\n'
printf 'Folder: %s\n' "$preview/packages"
echo 'Inspect deb-control.txt/deb-contents.txt and test the DEB upgrade before any publication.'
