# Feature parity: current status and historical notes

The historical prototype tables below refer to v0.0.3 through v0.0.11.
They are retained as engineering history, **not** a v0.0.33 status report.

For current v0.0.33: CPU, RAM, GPU, mounted-drive, network monitoring,
per-device selection, graphs, appearance, Settings and Wayland docking are
implemented and have undergone interactive checks on WReX. Alerts and full
feature parity remain incomplete. See README.md and docs/architecture.md.

---

# Sidebar Diagnostics Windows → Linux feature-parity tracker

Reference: https://github.com/ArcadeRenegade/SidebarDiagnostics
Reviewed: Monitoring.cs, Windows.cs, Settings.cs, Settings.xaml, Sidebar.xaml, GraphModel.cs, App.xaml.cs.

| Capability | Original Windows | Linux v0.0.3 status | Remaining work |
|---|---|---|---|
| CPU total load | yes | v0.0.1 ran on WReX | verify accuracy |
| CPU per-core, clocks, voltage, fans | yes | missing | discover and select sensors |
| CPU temperature | yes | v0.0.1 ran on WReX | make sensor selection robust |
| GPU load / VRAM / temperature | yes | v0.0.1 ran on WReX AMD | expand supported metrics |
| RAM used / % | yes | v0.0.1 ran on WReX | used/free/clock metrics |
| Disk capacity and throughput | yes | root capacity only | selected volumes and block-device I/O |
| Network upload/download | yes | all interfaces are displayed | adapter picker and hide virtual by default |
| Public IPv4 | yes | opt-in ipify HTTPS endpoint | per-user refresh configuration |
| Graphs | yes | 60 samples of Canvas plots | 15s/30s/1m/5m/15m, metric selection |
| Full-height edge dock | yes | **validated under WReX v0.0.2** | monitor hotplug/panel interactions |
| Workspace reservation | yes | **validated under WReX v0.0.2** | test panel conflicts and hotplug |
| Adjustable width | yes | slider, exact field/CLI, local settings | validate exact value entry and slider release |
| Select target display | yes | index and display list | stable monitor IDs and hotplug |
| Choose/reorder cards and individual sensors | yes | missing | configurable panel layout |
| Alerts | yes | missing | threshold engine / KDE notifications |
| Clock and machine name | yes | missing | UI display options |
| Themes / layout customization | yes | solid/translucent/floating + opacity | full KDE color scheme support, visual verification |
| Click-through / global shortcuts | yes | missing | Wayland-specific implementation/limits |
| Tray and run-at-login | yes | missing | user-controlled opt-in |
| Automatic updates | yes | intentionally excluded | never add |

This is a development status document, not proof of full functional parity.


## v0.0.4 configuration foundation

- Section enable/disable: implemented for current CPU/RAM/GPU/Disk/Network/Temperatures sections.
- Sensor enable/disable: implemented for current nonnetwork metric IDs.
- Network adapter enable/disable: implemented with physical-first defaults.
- Per-adapter download/upload: implemented; stored per interface name.
- Public IPv4 visibility/lookup opt-in: implemented with CLI override.
- Renaming hardware and reordering: not implemented.
- Grouping metric cards by device: not implemented.
- Local adapter IPv4 metric: not implemented.

## v0.0.10 hardware-specific Settings / CPU topology

- New hardware tabs: CPU, GPU, RAM, Drives, Network; separate Docking and Appearance tabs.
- CPU model and vendor use `/proc/cpuinfo`; online logical IDs and physical
  core/package identities use `/sys/devices/system/cpu` with a CPU-info fallback.
- Mixed SMT detected as a range. Missing physical topology remains unknown.
- Raw `cpu.core.N` metric IDs and persisted preferences are unchanged. The UI
  now labels them **Logical CPU N** rather than physical cores.
- GPU/RAM/Drive tab metrics are still limited to readings actually exposed by
  the current backend. Per-device drive inventory and non-AMD GPU metrics
  remain outstanding parity work.
- Native text rendering replaces outlines, pending Wayland visual test.

## v0.0.11 mounted-volume inventory

Unlike earlier builds that could only display `/`, the Drives tab now lists
mounted user-readable filesystems and allows selecting any of them. This is
filesystem monitoring, not unmounted physical-device discovery; mount paths
are the persistent selector identity. Drive I/O depends on available kernel
block counters. CPU/GPU temperature visibility is now independent.
