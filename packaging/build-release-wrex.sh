#!/usr/bin/env bash
# Local release candidate: build, test and stage DEB/source only.
# Never installs, runs apt/sudo, publishes to GitHub or edits KDE settings.
set -euo pipefail
script="${BASH_SOURCE[0]}"
if [[ "$script" != /* ]]; then
  script="$PWD/$script"
fi
# Check each prefix before resolving the source root so an alias to an
# allowed tree, including a symlink followed by /.., is still rejected.
prefix=''
remaining="${script#/}"
while [[ -n "$remaining" ]]; do
  prefix="$prefix/${remaining%%/*}"
  if [[ -L "$prefix" ]]; then
    echo 'STOP: Refusing a symlink in the release script path.' >&2
    exit 2
  fi
  [[ "$remaining" == */* ]] || break
  remaining="${remaining#*/}"
done
root="$(cd -P -- "${script%/*}/.." && pwd -P)"
authoritative="$HOME/development/sidebar-diagnostics-linux"
qualification="$HOME/development/sidebar-diagnostics-qualification/source"
if [[ "$(hostname -s)" != 'SubaruWRX' || "$EUID" == 0 ||
      ( "$root" != "$authoritative" && "$root" != "$qualification" ) ]]; then
  echo 'STOP: Run as a normal user on WReX / SubaruWRX from an approved source path.' >&2
  exit 2
fi
umask 022
set -o noclobber
for executable in cmake ctest cpack dpkg-deb ninja python3 sha256sum tee; do
  command -v "$executable" >/dev/null || {
    printf 'STOP: Missing required tool: %s\n' "$executable" >&2
    exit 2
  }
done
version="$(python3 "$root/packaging/make-source-archive.py" --version "$root")"
requested_email="${SIDEBAR_MAINTAINER_EMAIL-}"
expected_email="${SIDEBAR_MAINTAINER_EMAIL-59028744+JPetovello@users.noreply.github.com}"
if [[ -z "$expected_email" ]]; then
  echo 'STOP: The DEB maintainer override must not be empty.' >&2
  exit 2
fi
runtime="$root/.runtime"
candidate="release-candidate-v${version//./}"
if [[ ! -e "$runtime" && ! -L "$runtime" ]]; then
  mkdir -- "$runtime" || [[ -d "$runtime" && ! -L "$runtime" ]]
fi
if [[ ! -d "$runtime" || -L "$runtime" ]]; then
  echo 'STOP: Refusing unsafe runtime directory.' >&2
  exit 2
fi
cd -P -- "$runtime"
if [[ "$PWD" != "$runtime" ]]; then
  echo 'STOP: Unexpected runtime directory redirection.' >&2
  exit 2
fi
if [[ -e "$candidate" || -L "$candidate" ]]; then
  echo 'STOP: Release candidate destination already exists.' >&2
  exit 2
fi
attempt="$(mktemp -d ".release-attempt-v${version//./}.XXXXXX")"
cd -P -- "./$attempt"
attempt_path="$runtime/$attempt"
if [[ "$PWD" != "$attempt_path" ]]; then
  echo 'STOP: Unexpected release attempt directory redirection.' >&2
  exit 2
fi
printf 'Release attempt diagnostics: %s\n' "$attempt_path"

stage_candidate() {
  mkdir -- build
  cmake -S "$root" -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=ON \
    -DSIDEBAR_REQUIRE_LAYER_SHELL=ON \
    -DSIDEBAR_BUILD_RELEASE_PACKAGES=ON \
    -DSIDEBAR_MAINTAINER_EMAIL="$requested_email"
  cmake --build build --parallel 4
  ctest --test-dir build --output-on-failure --no-tests=error
  python3 -B "$root/tests/test_deb_payload.py"
  mkdir -- cpack
  cpack --config build/CPackConfig.cmake -G DEB -B "$(pwd -P)/cpack"
  if [[ ! -d cpack || -L cpack ]]; then
    echo 'STOP: Refusing unsafe CPack output directory.' >&2
    exit 1
  fi
  shopt -s nullglob
  debs=(cpack/*.deb)
  if (( ${#debs[@]} != 1 )) || [[ ! -f "${debs[0]}" || -L "${debs[0]}" ]]; then
    echo "STOP: Expected one $version DEB package." >&2; exit 1
  fi
  dpkg-deb --contents "${debs[0]}" > deb-contents.txt
  dpkg-deb --field "${debs[0]}" > deb-control.txt
  python3 "$root/packaging/validate-deb-payload.py" "${debs[0]}"
  [[ "$(dpkg-deb -f "${debs[0]}" Version)" == "$version" ]] || {
    echo 'STOP: DEB version differs from CMake project version.' >&2; exit 1;
  }
  maintainer="$(dpkg-deb -f "${debs[0]}" Maintainer)"
  if ! [[ "$maintainer" =~ ^Jeff\ Petovello\ \<[^[:space:]\<\>@]+@[^[:space:]\<\>@]+\.[^[:space:]\<\>@]+\>$ ]]; then
    echo 'STOP: Missing or invalid DEB maintainer contact.' >&2; exit 1
  fi
  if [[ "$maintainer" != "Jeff Petovello <$expected_email>" ]]; then
    echo 'STOP: DEB maintainer differs from the expected contact.' >&2; exit 1
  fi
  checksum="${debs[0]}.sha256"
  if [[ ! -f "$checksum" || -L "$checksum" ]]; then
    echo 'STOP: Expected a regular DEB checksum file.' >&2; exit 1
  fi
  (cd -P -- ./cpack && sha256sum -c -- "${checksum##*/}")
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
    grep -Fq "$required" deb-contents.txt || {
      printf 'STOP: Missing package payload: %s\n' "$required" >&2
      exit 1
    }
  done
  if grep -Eq '(upgrade-from-v|/\.runtime/|/\.updates/|/build/|/scripts/|PREVIEW-NOTICE)' deb-contents.txt; then
    echo 'STOP: Development content in release package.' >&2; exit 1
  fi
  mkdir -- packages || {
    echo 'STOP: Cannot create a fresh artifact directory.' >&2
    return 1
  }
  (
    cd -P -- ./packages
    if [[ "$PWD" != "$attempt_path/packages" ]]; then
      echo 'STOP: Unexpected artifact directory redirection.' >&2
      exit 1
    fi
    cat -- "../${debs[0]}" > "${debs[0]##*/}"
    cat -- "../$checksum" > "${checksum##*/}"
    python3 "$root/packaging/make-source-archive.py" "$root" .
  )
}
stage_candidate 2>&1 | tee /dev/fd/3 3> build.log

# Linux renameat2 publishes the whole candidate and refuses any destination
# created after the initial check, including an empty directory or symlink.
python3 - "$runtime" "$attempt" "$candidate" <<'PY_PUBLISH'
import ctypes
import os
import sys

runtime, attempt, candidate = sys.argv[1:]
directory_flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
try:
    runtime_fd = os.open(runtime, directory_flags)
    if not os.path.samestat(os.fstat(runtime_fd), os.stat("..")):
        raise ValueError("Runtime directory changed during staging")
    attempt_stat = os.stat(attempt, dir_fd=runtime_fd, follow_symlinks=False)
    if not os.path.samestat(attempt_stat, os.stat(".")):
        raise ValueError("Release attempt directory changed during staging")
    os.close(os.open("packages", directory_flags))

    rename = ctypes.CDLL(None, use_errno=True).renameat2
    rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int,
                       ctypes.c_char_p, ctypes.c_uint)
    rename.restype = ctypes.c_int
    rename_noreplace = 1
    if rename(runtime_fd, os.fsencode(attempt), runtime_fd,
              os.fsencode(candidate), rename_noreplace) != 0:
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error), candidate)
except (AttributeError, OSError, ValueError) as error:
    raise SystemExit(f"STOP: Cannot publish release candidate: {error}")
PY_PUBLISH
printf '\n=== WReX RELEASE CANDIDATE BUILT; NOT INSTALLED OR PUBLISHED ===\n'
printf 'Folder: %s\n' "$runtime/$candidate/packages"
echo 'Inspect deb-control.txt/deb-contents.txt and test the DEB upgrade before any publication.'
