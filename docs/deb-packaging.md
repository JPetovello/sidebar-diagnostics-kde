# DEB permissions and native qualification

Every release DEB payload entry must have numeric UID and GID `0:0`. Directories and `usr/bin/sidebar-diagnostics-kde` must have mode `0755`. The desktop launcher, eight hicolor PNG icons, copyright file, NOTICE and LICENSE must have mode `0644`. CMake sets the default permissions for directories it creates during installation. Both packaging scripts set umask `022` in their own shell after the WReX guard because the umask still applies to directory creation. For a manual CPack run, set umask `022` in the shell running CPack and validate the resulting DEB.

`packaging/validate-deb-payload.py` reads the data tar stream from `dpkg-deb --fsys-tarfile` without extracting or installing it. It checks the expected files and their parent directories, verifies the archive root if present, and rejects duplicates, unsafe paths, unexpected paths and types, malformed archives, and incorrect modes or ownership. The release workflow also checks the version, maintainer, checksum, required dependencies and release contents.

The release script refuses a symlinked `.runtime` and any existing versioned candidate destination. Each run stages its build, CPack output, logs and artifacts in a fresh private `.runtime/.release-attempt-v<version>.*` directory. The artifact directory must be newly created. Once all checks pass, a single same-filesystem, no-overwrite rename makes `.runtime/release-candidate-v<version>/packages` available with the DEB, checksum and source archive. The host C library and staging filesystem must support Linux `renameat2` with `RENAME_NOREPLACE`. A failed run keeps its attempt directory and any diagnostics already produced there, including `build.log`, CPack output, and the DEB contents and control reports when available. The attempt directory is diagnostic evidence.

The guarded script requires the exact DEB Maintainer field `Jeff Petovello <59028744+JPetovello@users.noreply.github.com>` when `SIDEBAR_MAINTAINER_EMAIL` is unset. Set that environment variable to a nonempty approved address to require an exact override. A manual CMake build accepts the same name as a cache variable.

## Standalone regression

Run from the source root.

```bash
python3 -B tests/test_deb_payload.py -v
python3 -B tests/test_release_staging.py -v
bash -n packaging/build-release-wrex.sh
bash -n packaging/build-preview-wrex.sh
```

The synthetic payload fixtures exercise metadata validation. Run the staging suite as a normal user. It exercises the production path guard and release workflow in disposable source trees, with a simulated WReX hostname and fake build and DEB tools. The suite covers both approved source locations, rejected paths and hostnames, exact maintainer matching, failure recovery, destination collisions and symlink rejection. The release script runs the payload regression suite and existing application CTests.

## Native qualification on WReX

The guarded release script requires the short hostname `SubaruWRX` and a non-root user. It accepts exactly two physical source paths, `$HOME/development/sidebar-diagnostics-linux` for the authoritative project and `$HOME/development/sidebar-diagnostics-qualification/source` for isolated qualification. All components of the script path must be free of symlinks.

The owner prepares the qualification directory separately with a complete copy of the corrected source tree. Run the procedure on WReX as your existing normal user with the distribution-provided Qt and LayerShellQt toolchain. It checks the isolated source location before creating runtime directories, moves each new candidate between runs to preserve its logs and packages, and uses temporary XDG configuration, data, state and cache directories for tests.

```bash
bash <<'BASH'
set -euo pipefail
qualification_root="$HOME/development/sidebar-diagnostics-qualification/source"
cd -P -- "$qualification_root"
source_root="$(pwd -P)"
if [[ "$source_root" != "$qualification_root" ]]; then
  echo 'Use the physical qualification source directory.' >&2
  exit 2
fi
version="$(python3 packaging/make-source-archive.py --version "$source_root")"
candidate="$source_root/.runtime/release-candidate-v${version//./}"
if [[ -e "$candidate" || -L "$candidate" || -L "$source_root/.runtime" ]]; then
  echo 'Use a fresh qualification checkout with no pre-existing candidate or runtime symlink.' >&2
  exit 1
fi
mkdir -p "$source_root/.runtime"
results="$(mktemp -d "$source_root/.runtime/deb-umask-qualification.XXXXXX")"
printf 'Qualification results: %s\n' "$results"

for mask in 002 022 077; do
  run="$results/$mask"
  mkdir -p "$run"/{config,data,state,cache}
  (
    umask "$mask"
    before="$(umask)"
    export XDG_CONFIG_HOME="$run/config" XDG_DATA_HOME="$run/data"
    export XDG_STATE_HOME="$run/state" XDG_CACHE_HOME="$run/cache"
    env -u SIDEBAR_MAINTAINER_EMAIL bash packaging/build-release-wrex.sh
    [[ "$(umask)" == "$before" ]]
  ) 2>&1 | tee "$run/build.log"
  mv -T --no-clobber -- "$candidate" "$run/candidate"
  [[ ! -e "$candidate" && ! -L "$candidate" ]]
  shopt -s nullglob
  debs=("$run"/candidate/packages/*.deb)
  [[ "${#debs[@]}" == 1 ]]
  python3 packaging/validate-deb-payload.py "${debs[0]}"
  dpkg-deb -f "${debs[0]}" Maintainer | tee "$run/maintainer.txt"
  grep -Fxq 'Jeff Petovello <59028744+JPetovello@users.noreply.github.com>' "$run/maintainer.txt"
done
BASH
```

Record each build log, `deb-contents.txt` and `deb-control.txt` for independent review. Compare the paths, numeric ownership and modes for all three masks. Check the maintainer override in a separate fresh candidate run using an approved override value and record the resulting Maintainer field. Review the source archive manifest and the existing upgrade qualification separately. Public release remains on HOLD until independent engineering acceptance.

## Legacy preview

`build-preview-wrex.sh` still uses the v0.0.34 candidate name and `SIDEBAR_BUILD_PREVIEW_PACKAGES`, which the current CMake project does not implement. The script stops if preview configuration does not produce `CPackConfig.cmake`. Its licence-pending banner and `PREVIEW-NOTICE.txt` describe the historical preview. The current release uses GPL-3.0-or-later and retains the ArcadeRenegade attribution in the project notices.
