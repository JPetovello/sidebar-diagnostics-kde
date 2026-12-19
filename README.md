# Sidebar Diagnostics for KDE Plasma

A native Linux C++20 / Qt 6 / QML hardware-monitoring sidebar for KDE Plasma 6
on Wayland. Inspired by [Sidebar Diagnostics by ArcadeRenegade](https://github.com/ArcadeRenegade/SidebarDiagnostics),
but independently implemented for Linux.

**Version:** 0.1.0 (initial public beta).

**Licence:** GNU GPL version 3 or later (`GPL-3.0-or-later`); see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).

**Target platform:** Ubuntu 26.04 LTS, KDE Plasma 6,
Wayland, amd64.

This initial beta has been tested on physical hardware and in a clean
Kubuntu virtual machine. Hardware sensor availability varies by system.
Not all hardware and monitor hot-plug configurations have been qualified.

## Screenshot

<img src="docs/screenshots/sidebar-diagnostics-preview.png" alt="Sidebar Diagnostics running on KDE Plasma" width="255">

## Features

- CPU, RAM, GPU, mounted filesystem and network metrics, with standard
  utilization/capacity bars, prominent network transfer speeds and opt-in line history.
  Section visualizations can be Standard, Line graph or None in Settings → Graphs.
  Rates use MB/s, with automatic KB/s/B/s units for small transfers; disk capacity uses GiB.
- Individual sensor, drive and network adapter selection; custom hardware names.
- Left/right Wayland docking, live monitor switching, workspace reservation,
  bottom-panel clearance and width control.
- Solid/translucent/floating appearance, fonts, colours, visualization options and
  preference persistence.
- Optional public IPv4 lookup through api4.ipify.org, **disabled by default**;
  CLI `--no-public-ip` always blocks it.
- Manually initiated **public** GitHub release checking, without automatic updates or downloads. It cannot access private releases.
- Optional automatic startup when signing in to KDE Plasma.

Some sensors depend on available Linux kernel/hardware interfaces. GPU monitoring
uses a single DRM GPU, prefers the AMD-style utilization interface and can report
independent hwmon temperature/clock or VRAM data where available. Full NVIDIA,
Intel and multi-GPU monitoring is not claimed. CPU clock is CPU 0's reported
frequency (or the first `/proc/cpuinfo` MHz value), not an all-core average. CPU
topology is discovered at startup; CPU temperature uses k10temp/coretemp.
Settings report read/write failures in the Settings header; a warning persists
for the session because Qt retains the first error. Unmounted
filesystem volumes are not included in the Drives view. Alert thresholds and
complete feature parity with the Windows application are not yet claimed.
The saved alert-colour setting is reserved for future alert functionality.

## Automatic startup

To launch Sidebar Diagnostics automatically when you sign in to KDE Plasma,
open Settings → About and enable **Start automatically at login**.

To disable automatic startup, uncheck the option.

Automatic startup is disabled by default on a fresh installation. No
additional configuration is required.

Automatic startup uses the XDG autostart launcher and the sidebar's saved
docking settings. The checkbox can also disable an exact per-user copy
of the packaged launcher created by KDE. Manage customized launchers in KDE
System Settings.

## Build from source

Requires Qt 6.5+ Core, Gui, Qml, Quick, QuickControls2, Network, CMake 3.21+,
a C++20 compiler. Native docking requires LayerShellQt 6.6.4 or a newer
compatible version; the verified target is Ubuntu 26.04 with Qt 6.10.2 and
LayerShellQt 6.6.4. The Qt-only preview was audited with Qt 6.8.2; Qt 6.5–6.7
are the configured minimum range, not independently validated targets.
Qt Test is required for release builds.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSIDEBAR_REQUIRE_LAYER_SHELL=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Install manually only after reviewing the CMake install prefix and runtime dependencies.
The installed KDE launcher uses `sidebar-diagnostics-kde --layer-shell` and respects saved workspace-reservation preferences. New installs reserve space by default; explicit CLI flags override and persist the choice.
Preferences are stored at the user's XDG configuration directory, normally
`~/.config/sidebar-diagnostics-kde/`.

## Release packaging

The maintainer's guarded `packaging/build-release-wrex.sh` script, on WReX,
creates a tested DEB and filtered source tar.gz without installation, sudo,
or GitHub publication. Distribution packages are DEB-only; other Linux users
can build from the source archive. The initial public beta was released on
December 19, 2026. Published packages are available from
[GitHub Releases](https://github.com/JPetovello/sidebar-diagnostics-kde/releases).
Future releases require appropriate engineering qualification, installed
package testing and review of package artefacts. The DEB uses the owner-approved maintainer contact configured in CMake. To
change the address, set `SIDEBAR_MAINTAINER_EMAIL` in the environment when
running the release builder (or as a CMake cache variable when configuring manually).

The source archive uses the explicit `packaging/source-files.txt` manifest,
including original SVG artwork; editor backups and generated files are not
implicitly added. The source archive and installed packages intentionally exclude historical
`upgrade-from-v*.py` development scripts, `.updates` archives and development
runtime settings. The DEB includes full licensing notices and app icons.
See the [DEB permissions and native qualification procedure](docs/deb-packaging.md).

## Documentation

See [`CHANGELOG.md`](CHANGELOG.md), [`docs/architecture.md`](docs/architecture.md)
and [`docs/licensing.md`](docs/licensing.md).

**After upgrading:** quit and restart Sidebar Diagnostics so the running GUI and its private drive helper use the same protocol version.
