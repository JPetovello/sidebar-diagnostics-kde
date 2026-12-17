# v0.1.0 release-candidate packaging note

- The installed app uses XDG user settings and no development-folder runtime.
- GPL-3.0-or-later text and attribution are bundled in packages and source.
- A guarded WReX release builder produces DEB and source archives only.
- Historical notes below document previous development milestones.

# Architecture and release-review notes (v0.1.0 candidate)

Sidebar Diagnostics is an independently authored Linux C++20/Qt6/QML application.
It uses Qt Quick for the sidebar and a separate Settings window, LocalSensors
for read-only Linux hardware sampling, GroupedSensorsModel to group visible
readings, MonitoringPreferences and GraphPreferences for saved choices, and
DockController/LayerShellQt for Wayland anchoring and workspace reservation.

## Configuration and isolation

- WReX development launcher sets XDG_CONFIG_HOME to the project's
  `.runtime/config` and `SIDEBAR_DIAGNOSTICS_DEV_RUNTIME=1`. Existing settings
  filenames and values stay compatible.
- A normal installed application uses the user XDG config location under
  `sidebar-diagnostics-kde/`; it does not assume the executable lives under `build/`.
- No root privileges are required to execute the program. Installer privileges
  are separate from application privileges.
- Optional public IPv4 HTTPS lookups are opt-in for new installs and disabled
  unconditionally by `--no-public-ip`. Checking GitHub releases is a distinct,
  manual-only request on button click. No telemetry or automatic update action.

## GPU identity and graph units

The first usable DRM device is selected with utilization-capable devices preferred.
Once selected, its identity remains stable through temporary unavailable readings;
removal or a confirmed replacement triggers reselection. Fan, voltage and board
power are eligible telemetry even on devices with no utilization counter.
Friendly names use sysfs and, optionally, the installed distribution PCI ID database
(up to 8 MiB from a standard local path). No `lspci` child process is started.
Names may differ if a distribution's PCI database is absent or differs from its
`lspci` provider; saved custom hardware names continue to use the same hardware ID.
Graph axes use explicit sensor units, never user-controlled display-label text.

## Mounted storage polling

Mount discovery reads only bounded `/proc/self/mountinfo` metadata (4 MiB).
No mounted-path lookup is performed on the GUI thread. Block counters remain
at 1 Hz. Each filesystem's capacity and optional display label are queried
by a separate headless invocation of the same executable, due normally every
10 seconds. The parent accepts exactly one version-2 volume reply (at most
1 MiB). Before applying success or failure, it verifies the requested path,
mount ID, block-device number and filesystem type against fresh mount metadata
and the cached inventory. This rejects obsolete callbacks even before the next
inventory refresh when a numeric ID is reused with different backing metadata.
Capacity becomes unavailable after a failed probe for the current identity or
30 seconds without a successful sample. Metadata remains selectable while
capacity is unavailable. Identity changes clear old capacity and throughput
history. A remount that reuses every identity field is indistinguishable from
the original mount using these fields alone.

At most four capacity workers may hold slots at once per user, including
concurrent or restarted application instances. Nonblocking `flock` locks are
inherited by the children in a private per-UID directory under `/tmp`; do not
remove this directory or its four empty lock files while a helper may exist.
A five-second deadline requests SIGKILL without waiting on kernel I/O. A
still-live child retains its slot even when the GUI exits; while the GUI is
alive, an application-owned timer reaps children of destroyed controllers.
A healthy mount can use other free slots while a failed one remains held.
If all slots remain stuck, metadata and other sensors continue, but capacity
polling waits for a slot to become available and resumes on a later sampling
tick. After an obsolete worker times out, a remount at the same path can use a
free slot. Each scheduler allows at most two live workers per path and keeps
tracking the old child until it can be reaped. Linux D-state termination is not
guaranteed.

The mount inventory now comes directly from kernel metadata, so some real
mounts which Qt previously omitted may appear (virtual filesystem types are
filtered explicitly). Capacity validity is separate from inventory membership.
Restart Sidebar Diagnostics after package upgrades: old and new private helper
protocols are deliberately incompatible and the new executable rejects legacy
helper requests before opening a GUI. No system Qt upgrade is required.

## Known limitations and release gates

- User-visible monitoring depends on available kernel interfaces; unmounted disks
  do not appear in the mounted-volume inventory. Block I/O is unavailable when
  Linux does not expose counters for the relevant mount device.
- Display selection persists a screen index across restarts. During a running
  session it tracks the selected live output across index changes. Removal
  remaps to the primary remaining screen (or first available fallback); it
  does not automatically jump back when a removed monitor returns. Physical
  removal of the selected BenQ and reconnection on WReX passed live testing
  after the LayerShellQt surface-lifecycle correction. Other display ordering
  and compositor combinations remain unverified.
- Historic v0.0.3 proof-of-concept notes are preserved in CHANGELOG.md. They
  are not the current status of sensor selection, themes or docking.
- Alerts, notifications, system-tray integration, start-at-login and full parity
  with the upstream Windows app are not yet implemented or verified.
- Installed DEB acceptance, licensing/notice review, and source-release
  validation remain open; other Linux distributions can build from source.
- CMake install rules stage only the runtime executable, .desktop entry and
  hicolor icons; developer upgrade scripts and archives are excluded.
- Historical 0.0.34 preview packages are not public-release artifacts.
  The current candidate uses the approved GPL-3.0-or-later licence.
- The alert colour is persisted for future functionality; no threshold-alert
  consumer is implemented.
- Qt QML imports require explicit Debian runtime dependency metadata.

## Audit safety rules

- Do not execute unknown sensor targets or change KDE display settings.
- Do not write beyond app user configuration and explicit development paths.
- Do not publish or alter the GitHub repository without project-owner approval.
- Finish the independent second audit, package install/upgrade/uninstall
  verification before publishing v0.1.0.
