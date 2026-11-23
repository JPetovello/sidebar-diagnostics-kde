## v0.0.19 — Configurable section graphs (candidate)

Open **Settings → Graphs** to select a global graph colour (palette, hex, or picker), individual section colours, a grid, line thickness, graph visibility, and a 15-second-to-15-minute history window. The first available numeric reading in each hardware section remains its sparkline; selecting a different graph metric is a later milestone. History is held only in bounded RAM and fills gradually after launch. Per-section overrides inherit the default until explicitly changed. Restore graph defaults resets only `.runtime/config/graphs.ini`. The ninth CTest suite covers settings and history-window helper logic.

## v0.0.18 — Sidebar icon rendering hotfix

The v0.0.17 live screenshot confirmed that the bundled CPU, RAM and GPU
icons were rendered as nearly solid white blobs in the transparent Wayland
layer-shell surface, although the same artwork rendered correctly in the
normal Settings window.

- The five existing bundled SVG/PNG designs remain the source artwork and
  continue to appear unchanged in the Settings tabs.
- Only the sidebar renders equivalent outline geometry using standard Qt Quick
  rectangles/borders instead of the image-texture path. This bypasses the
  observed layer-shell-specific raster artifact without new dependencies.
- The icon remains on the left of each section title, with the saved size
  controlled by Appearance. All text, sensor, background and docking logic
  remains untouched. No KDE icon theme or external asset is used.
- The fix needs a visual check on WReX; build/upgrade tests alone cannot prove
  how KWin composites transparent layer-shell content.

Upgrade from verified v0.0.17 using `scripts/upgrade-from-v0.0.17.py`.
The installer retains the existing `.runtime/`, `build/` and `.updates/` data.

## v0.0.17 — Settings screen-size warning hotfix

- Fix repeated QML `TypeError: Cannot read property 'width/height' of undefined`
  at `MonitorSettingsWindow.qml:12/14` on opening and closing Settings.
- The QML `Window.screen` object supports `width` and `height`, but not the
  C++-only `availableGeometry` property. Use the supported properties with
  a Wayland-safe startup fallback.
- No monitor preferences, persisted geometry, layer-shell docking or KDE panel
  settings are modified. Existing settings-window dimensions are preserved.
- Upgrade only from verified v0.0.16 source using `scripts/upgrade-from-v0.0.16.py`.
  Build and live-test on WReX. This package has not been compiled on WReX.

# Sidebar Diagnostics for Linux — v0.0.17

Development-only, WReX-guarded source upgrade from v0.0.13. The known-good
LayerShellQt docking, workspace reservation, KDE auto-hide taskbar clearance,
transparency and graphing remain unchanged.

### What changed

- Dedicated **CPU, GPU, RAM, Drives, Network, Docking and Appearance**
  tabs in the normal Settings window (gear → Settings).
- CPU tab detects vendor (AMD, Intel, or other), processor model, architecture,
  **online logical processors**, physical core and package counts (only when
  the kernel reports unambiguous topology), and threads-per-core. For hybrid
  CPUs, the CPU tab reports the mixed per-core thread counts.
- Individual CPU checkbox count follows the hardware. There is no 32-CPU
  hard-coded limit. Every logical processor is off by default; Enable all /
  Disable all apply changes in a single saved batch.
- Clear hardware-specific metric selectors; existing monitoring.ini state
  preserved. Network retains its selected physical and virtual adapters.
- Remove QML text outlines causing thick/fuzzy text; use native Qt text
  rendering and KDE's normal application font.

### Notes

Physical cores and online logical processors are **not interchangeable**.
When core/package topology is unavailable (common in some virtual machines),
the physical core count is shown as **Not reported**, not guessed. The
current per-processor usage readings correspond to Linux `cpuN` logical
processors. Full physical-core aggregate usage would be a separate feature.

### Upgrade and test

Run the integrity-checked `scripts/upgrade-from-v0.0.10.py` in the versioned
ZIP, after stopping the app. It preserves `.runtime/`, `build/`, `.updates/`
and all non-manifest files. Then run `scripts/build-local.sh` and
`scripts/run-local.sh` on **SubaruWRX / WReX**.

No system-wide packages, GNOME applications, update services or KDE settings
are installed or changed. No automatic updates or telemetry.

**Status:** package/upgrade checks can be performed offline; WReX must build
and visually test the new QML tabs and CPU detection.

## v0.0.12 — per-device names, volume selection and temperatures

- **CPU and GPU:** Type an optional display label in each hardware tab and press
  Apply/Enter, or press Reset to restore the detected label. This changes sidebar
  text only, stored in `.runtime/config/monitoring.ini`. It doesn't touch system
  identification data or drivers. An override follows the detected vendor/model
  identity (CPU), or PCI ID + subsystem + slot identity (GPU), and normally won't
  carry over to a different device. Identical replacement hardware cannot always
  be distinguished without a hardware serial number.

- GPU names come from the driver/local `lspci`/`pci.ids` descriptions; the app contains
  no GPU model table or RX-9070-specific naming branch.

## Additional v0.0.12 changes

- The **Drives** tab discovers mounted, usable filesystems through Qt's
  `QStorageInfo` (read-only). It lists the mount path, filesystem type, and
  backing device name when available. Root (`/`) is enabled by default;
  other discovered mounts are opt-in. Selections persist per mount path.
- Each selected volume can display usage percent, used/available capacity,
  and read/write activity if that specific mount has readable kernel block
  counters. Non-block mounts may offer capacity metrics only. Unmounted raw
  disks are not yet monitored.
- CPU and GPU temperature are now independent metric checkboxes in their
  respective Settings tabs; old shared-temperature preference is migrated.
- Root metric identifiers and saved preferences remain compatible. The
  existing KDE docking, bottom-panel clearance, typography, and appearance
  code have not been changed.

**Verification:** Source package integrity and upgrade checks can run here;
C++/QML compilation and live tests require the Qt installation on WReX.


## Typography controls (v0.0.12)

Settings → Appearance includes an installed-font selector and font picker, precise 8–26 pixel size, native colour pickers and manual `#RRGGBB` inputs, separate alert colour, and left/right alignment. The settings are persisted at `.runtime/config/sidebar-diagnostics.ini` under `appearance/*`. Text remains native-rendered without outlines. The alert colour is stored but not used until metric threshold alerts are implemented.

`QtQuick.Dialogs` must be installed. On Ubuntu 26.04 the runtime QML package is `qml6-module-qtquick-dialogs`; check with `dpkg-query -W -f='${Status}\n' qml6-module-qtquick-dialogs`. No network use or automatic updates are added.

## v0.0.13 — compact font chooser and Appearance settings

- **Appearance → Size and spacing** now contains the width slider and exact pixel-width field. The width setting, keyboard behaviour and Wayland exclusive zone are unchanged.
- **Docking** retains monitor, dock edge, reserved workspace and bottom Plasma panel clearance.
- The font-family dropdown and oversized native font dialog are replaced with a compact, searchable in-window popup. Installed font families are discovered only on opening and shown in a virtualized list. You can preview and choose a family without modifying the font size.
- Font size remains an independent 8–26 pixel field; this avoids the `-1` size reported by the former platform font picker.
- Saves all settings in the project's `.runtime/config` directory. No KDE changes or automatic downloads.

## v0.0.14 — bundled category icons

- Five original white symbolic SVG icons are bundled as **CPU**, **RAM**, **GPU**,
  **Drives**, and **Network**. They appear immediately to the **left** of each
  sidebar category heading and in the corresponding Settings hardware tabs.
- Settings → Appearance → **Section icons** adjusts the sidebar icon size between
  **12 and 36 pixels** (default 20), saved in
  `.runtime/config/sidebar-diagnostics.ini` as `appearance/sectionIconSize`.
  Tab icons are capped at 24 px to keep the seven tabs compact.
- The app uses SVG via Qt's image loader when available, with included PNG
  fallbacks. No KDE/Breeze icon theme or new system packages are required.
- No sensor, GPU identification, network, transparency, margin, or docking logic
  was changed. Run the WReX build and tests to validate the QML runtime.

## v0.0.15 — Settings window size, tab contrast and icons

The Settings window's dimensions are saved to `ui/settingsWindowWidth` and `ui/settingsWindowHeight` in `.runtime/config/sidebar-diagnostics.ini` when resized (debounced) or closed. Default: 960 × 1160 logical pixels. On larger screens the **Appearance** page's natural height determines the minimum Settings height; smaller screens limit the minimum to the usable screen and retain vertical scrolling. The window's width minimum is 860 logical pixels when the display can accommodate it. Settings changes do not affect layer-shell docking or KDE's actual panel configuration.

Tabs use a dark, borderless appearance with a thin blue active indicator. Both sidebar and Settings category icons load the project's bundled transparent PNG renderings derived from the SVG artwork. System/KDE icons are never used. Existing icon-size and text-size preferences remain unchanged.

Upgrade from an unmodified v0.0.14 source using `scripts/upgrade-from-v0.0.14.py` in the ZIP. The upgrader preserves `.runtime/`, `build/`, `.updates/` and local application preferences. Run `scripts/build-local.sh` on WReX to compile and execute unit tests, then live-test resize persistence and icon appearance.

## v0.0.16 — Settings window sizing fix

Version v0.0.15 could calculate an invalid minimum if `screen.availableGeometry` was still 0 by 0 when QML created the Settings window. It could then save that tiny size. v0.0.16 falls back to normal screen dimensions until Qt reports usable screen geometry, enforces a minimum 960 × 1160 logical pixel window where screen space permits, and restores requested geometry after showing. Saved dimensions from the earlier bug are repaired automatically; manual resizes above the minimum are still remembered. On smaller screens the window fits the available display and its tabs remain scrollable. No KDE configuration or sidebar docking changes.

Upgrade using `scripts/upgrade-from-v0.0.15.py`; the guarded updater preserves project-local `.runtime`, `build` and `.updates` folders. Run `scripts/build-local.sh` then `scripts/run-local.sh` on WReX to compile and live test.
