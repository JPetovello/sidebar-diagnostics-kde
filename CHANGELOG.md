# v0.1.0 release candidate — not yet published

- Initial public release candidate for Ubuntu 26.04 LTS,
  KDE Plasma 6 and Wayland on amd64.
- Native regression testing and functional acceptance completed
  on physical hardware and a clean Kubuntu virtual machine.
- Harden DEB payload permissions, ownership validation and
  atomic release artifact staging.
- Bound filesystem probe workers and reject obsolete results
  after mount identity changes.

- Built-in automatic startup control under Settings → About, disabled by default.

- Audit M5/M6: filter Settings metric delegates and instantiate only active icon artwork; bound public IPv4 and manual GitHub replies, cancel disabled IP requests, and identify stale addresses.

- Keep the sidebar window alive when its layer surface is dismissed on output
  removal; recreate the surface on the remaining output even if hidden.

- Require the verified LayerShellQt 6.6.4 baseline for docking builds.
- Track the selected live output across monitor reordering and remap through
  the existing native surface path when that output disappears.
- Draw numeric graphs using paired monotonic timestamps and restart the
  visible trace after a prolonged sampling gap.

- Retain manual public GitHub release checking; clarify unavailable public release responses.
- Validate sensor recovery, counter resets and device replacement with deterministic fixtures.

- Isolate mounted filesystem capacity and discovery in a bounded headless helper.
- Refresh capacity every 10 seconds and on mount changes; retain 1 Hz block I/O,
  remembered selections, and automatic mount/unmount visibility.
- Time out stalled scans without waiting for blocked kernel I/O at shutdown.

- Audit hardening: preserve saved overlay choice from the KDE launcher, defaulting
  new installations to reserved space.
- Declare required Qt Wayland and layer-shell runtime plugins in the DEB.
- Correct drive-sort strict ordering; reject release builds with zero tests.
- Clarify manual public-release checks and remove duplicate About credit wording.

- Keep accepted v0.0.36 monitoring, inline Public IPv4, multi-monitor docking, and icons.
- Refine Appearance tab typography to prevent clipping on the standard Settings width.
- Use consistent dark Settings buttons regardless of Qt platform style.
- Publish GPL-3.0-or-later licence, copyright, ArcadeRenegade credit and package metadata.
- Embed full licence and notices in the DEB and source archive.
- Generate release candidate DEB and filtered source tar.gz without development upgrade scripts.

- Invalidate missing sensor readings on each poll instead of silently retaining a last-known reading as current.
- Reset disk I/O baselines after counter/source failures, and GPU history on selected hardware changes.
- Exclude unavailable and textual IPv4 readings from section graph selection.
- Added grouped graph regression cases for stale readings and IPv4-only graphs.

- v0.1.0 visualization candidate: Standard capacity/utilization bars by default;
  per-section Line graph and None remain selectable. Disk history uses read/write
  rates, never static capacity; all optional histories identify their sensor and
  units. Network and disk transfer speeds use MB/s with small-rate scaling.
  RAM exposes page cache and swap usage when the Linux kernel provides them.

# v0.0.36 — Consistent Settings tab icons

- Add matching bundled 24×24 white line icons for Graphs, Docking and Appearance.
- Use the established SectionIcon component for all nine Settings tabs without
  changing the tab order, pages, approved colours, dark buttons, or About layout.
- Keep the corrected Public IPv4 inline row from v0.0.35 and the explicit
  public-IP opt-in/privacy behaviour unchanged.
- Development source update only; installed v0.0.34 DEB remains untouched.

# v0.0.35 — Public IPv4 as a normal Network metric

- Display Public IPv4 as a single label/value row inside the Network card,
  immediately after network adapter readings and before the Network graph.
  Remove the former separator, subheading, status footer and in-card Refresh
  control. Keep manual Refresh available in Settings → Network instead.
- Retain opt-in HTTPS lookup, five-minute refresh, `--no-public-ip` override,
  saved monitoring preferences, sensor ordering, all approved appearance modes,
  and the dark Qt Quick Controls button styling.
- Development-only update. Installed v0.0.34 DEB is not changed by this ZIP.
  Public v0.1.0 remains pending licensing/source/package finalization.

# v0.0.34 — Local package preview (licence pending)

- Add explicit CPack metadata for non-public package preview artifacts.
- Require LayerShellQt when building a package, rather than silently
  producing a window-only build whose installed KDE launcher would fail.
- Declare QML runtime dependencies explicitly (not discoverable by ELF scan),
  use dpkg-shlibdeps for native shared-library requirements, and include a
  clearly marked temporary licensing notice for internal evaluation only.
- Provide a guarded WReX preview builder: clean release build, 11 CTests,
  non-installing package creation and payload/dependency inspection.
- Do not modify local application preferences, UI layout, existing builds,
  Git history or the v0.1.0 licence decision.

# v0.0.33 — Pre-release source cleanup and install-path foundation

- Centralize user configuration paths. Preserve all WReX development `.runtime/config`
  files while installed applications use namespaced user-XDG configuration.
- Make optional public IPv4 lookup off by default on fresh installations; preserve
  explicit saved choices and the `--no-public-ip` command-line override.
- Remove hard-coded WReX source path from the runtime external-link launcher.
- Add CMake install rules for the executable, KDE desktop entry and eight hicolor
  icons, excluding historical development update scripts and local archives.
- Add a configuration-path test, explicit privacy-default persistence test, and
  adjust the public IPv4 opt-in test fixtures. Keep QML appearance unchanged.
- Refresh README and architecture notes to describe current functionality and
  explicitly list pending source licensing, packages and runtime verification.
- Internal development update only: v0.1.0 is not yet a public release.

# v0.0.32 — Refresh per-drive metric controls after enabling a drive

- Fix the five individual metric checkboxes remaining disabled after selecting
  an opt-in drive, because their QML `enabled` binding previously did not
  depend on MonitoringPreferences.revision.
- Keep the existing immediate save/restore behavior, selection defaults and
  per-drive metric preferences. No sensor sampling or layout changes.
- Retain v0.0.31 per-drive metric grouping and all approved UI and docking fixes.
- Include a reversible, SHA256-guarded local upgrade; do not publish GitHub.

# v0.0.31 — Keep per-drive I/O with its drive readings

- Group each drive's capacity and read/write readings together in the Drives
  section rather than grouping all drives' capacity data ahead of their I/O.
- Preserve the selected drives, existing sensor IDs, per-drive metric toggles,
  accurate sample readings, root-first mount ordering and one header per drive.
- Add a regression test with root and Linux Backup mount readings arriving
  in the same order as the real sampler; test hiding individual metrics/drives.
- Make no changes to the approved UI, multi-monitor docking, Settings layout,
  KDE display settings or stored preferences.
- Set internal development version to 0.0.31 (public 0.1.0 is still pending).

# v0.0.30 — Match Settings hardware tab order to sidebar

- Put Settings hardware tabs in CPU → RAM → GPU → Drives → Network order,
  matching the approved live sidebar section order.
- Reorder the corresponding RAM and GPU StackLayout pages alongside the tab
  buttons so selecting either tab opens its correct hardware settings.
- About stays in its original first position; Graphs, Docking, Appearance,
  and all other controls and their positions remain unchanged.
- Preserve v0.0.29 live-monitor switching, independent Settings window,
  approved visuals, icons, existing sensor preferences and KDE configuration.
- Update development version and UpdateChecker test fixtures to 0.0.30.

# v0.0.29 — Keep Settings visible when switching displays

- Fix Settings unexpectedly disappearing during live DP-1/DP-2 sidebar moves.
  `MonitorSettingsWindow` is a nested QML Window; Qt automatically made it
  transient to the sidebar. When v0.0.28 remapped the sidebar's Wayland layer
  surface, Qt/KWin also hid its transient Settings window.
- Explicitly set `transientParent: null` on the Settings window instance to
  keep Settings independent of the sidebar's temporary hide/show. This follows
  Qt Quick's documented mechanism for opting out of automatic transient parent.
- Preserve the proven v0.0.28 native-surface remapping, monitor persistence,
  workspace reservation, Settings UI, icons, approved header and preferences.
- Update version display and matching UpdateChecker tests to v0.0.29.
- Requires live visual acceptance under KDE Plasma/Wayland on WReX before
  declaring the Settings persistence issue resolved.

# v0.0.28 — Live monitor switching (Wayland trial)

- Fix the monitor selector not moving an already-running docked sidebar:
  unmap/destroy *only the existing sidebar's native platform surface*, select
  the requested QScreen and re-show it. The layer-shell protocol chooses its
  output when the native surface is created; merely changing the QScreen of
  an already-mapped surface did not move it on WReX.
- Reapply the existing LayerShellQt edge, margins, and exclusive-zone
  configuration before remapping. Settings window, saved appearance, graphs,
  hardware readings, application icons and the approved centered header are
  unchanged.
- The new screen index is persisted after the native surface is remapped;
  selecting a monitor at startup remains unchanged. KDE monitor layout is
  never changed.
- This is a reversible live test; monitor moves and old-display workspace
  restoration must still be visually verified on WReX.

# v0.0.27 — Wayland window-icon transport diagnostic

- On native Wayland, use the existing `io.github.jpetovello.SidebarDiagnostics`
  desktop-file identity and installed hicolor icon instead of manually
  supplying an in-memory PNG icon to every Qt window. This tests whether
  the title-bar color artifacts are caused by Qt 6.10's explicit Wayland
  icon-buffer path. The Task Manager icon was already correctly resolved.
- Keep the approved v0.0.25 sidebar title, About screen, monitoring and graph
  logic untouched. Preserve application icon art at 32 px and above.
- Keep the existing C++ bundled application icon on X11/other platforms.
- Reverse the rejected v0.0.26 small-icon project-source changes; user-local
  KDE icon registrations are *not* modified automatically.
- This is a guarded development diagnostic, not a confirmed fix until WReX
  visual verification. No new dependencies, auto-updates, Git writes or licence.

# v0.0.25 — Plain centered sidebar header spacing refinement

- Return to the original unboxed, centered two-line monitoring-sidebar header
  (the v0.0.24 boxed/accent design was rejected and reverted).
- Reduce header height, lower the title slightly within that space, and tighten
  only the gap above the first CPU/hardware section. The exact header words,
  font choices, alignment, normal hardware card spacing, graphs, and readings
  are unchanged. Existing floating-mode transparency remains intact.
- No About-tab changes, link changes, icon resources, desktop registrations,
  KDE configuration, user preferences, system installation, or Git operations.
- v0.0.23 -> v0.0.25 is intentional: v0.0.24 was a rejected experiment.
  Installer includes a guarded --revert option for this experiment.

# v0.0.23 — App identity and desktop link correction

- Approved centered blue/cyan system-monitoring icon added from original generated artwork, with PNG sizes for Qt windows and KDE hicolor theme. The original high-resolution PNG is preserved for future release packaging.
- Give the Qt/Wayland process a matching freedesktop application ID and embedded window icon; stage a desktop entry and provide an explicit, guarded user-only launcher registration script. No automatic desktop registration or system-wide install is performed by the ZIP installer.
- Open the ArcadeRenegade original-project link (and GitHub Releases) via a dedicated desktop-browser launcher, restoring ordinary user XDG paths when the development runner overrides them. Show a selectable URL if browser launch fails.
- Remove the development-only Settings footer and Development Build section. Keep the About credit, privacy statement, manual update checker, sidebar layout, docking, graphs and monitoring unchanged.
- Update version metadata and version-comparison test fixtures to 0.0.23. No Git writes, licence change or public publishing.

# v0.0.22 — Qt QML module policy correction

- Explicitly opt into the supported `QTP0004 NEW` QML module-directory behaviour on Qt 6.8+, retaining compatibility with Qt 6.5–6.7 by checking the policy first.
- Register `qml/AboutIcon.qml` with the same root-level `QT_RESOURCE_ALIAS` mapping as the other QML components. Keep the original About icon implementation and ArcadeRenegade attribution unchanged.
- Update application/version metadata to v0.0.22 and refresh the update-checker tests to compare against the correct installed version. No automatic update checks.
- Preserve the centered two-line monitoring-sidebar header, monitoring features, graphs, Settings, personal preferences, dock geometry and Wayland layer-shell behaviour.
- Development-only ZIP installer. No system packages, licence decision, release, Git commit/push or public publishing.

# v0.0.21 — Centered sidebar title and original-project attribution

- Center the sidebar header on two lines: **Sidebar Diagnostics** and **for KDE Plasma**.
- Keep the application version out of the visible sidebar header; show it in Settings → About.
- Add a credit in the About tab to ArcadeRenegade, creator of the original Windows Sidebar Diagnostics, with a clickable link to its GitHub repository.
- Preserve the rest of About, all monitoring/graphs, manual-only update checks, docking, settings and privacy behaviour.
- Development build only. No public release, licensing decision, Git commit/push, system install or package publishing.

# v0.0.20 — KDE Plasma application identity and README cleanup

- Rename the visible app title, Settings title, help text and executable to Sidebar Diagnostics for KDE Plasma / `sidebar-diagnostics-kde`.
- Keep the existing local development checkout, saved configuration paths, QML module URI and Wayland layer-shell scope stable for compatibility.
- Replace the accumulated version notes in README with concise project guidance; historical text remains retrievable through Git history.
- Make the sidebar header a single fitting title without a version label.
- Add an About tab as the first Settings page, with a custom-drawn icon, version and privacy information.
- Add an explicit manual-only GitHub release check and link, with no downloader or installer.
- Plan public release assets in DEB and source archive formats.
- No sensor, graph, docking or monitoring-preference behaviour changes.

# v0.0.19 — Configurable section graphs

- Add a Graphs tab with a global default colour, seven presets, a custom hex field and a native colour picker.
- Allow CPU, RAM, GPU, Drives and Network to override the graph colour or inherit the default.
- Add per-section/global graph visibility, 1–5 px line thickness and optional grid lines.
- Add 15 s, 30 s, 1 min, 5 min and 15 min history windows; retain up to 901 timestamped samples per sensor in bounded memory and render at most 240 points.
- Store graph settings in project-local `.runtime/config/graphs.ini`; add a ninth CTest suite.
- Preserve KDE docking, sensor identification, saved display names, typography and Settings geometry.
- Verified on WReX (9/9 CTest suites) and committed directly to private GitHub `main`.
- Removed the top-right Settings gear; right-click opens Settings/Quit.
- Corrected five deprecated QML onActivated signal handlers.

# v0.0.18 — Outline icon rendering on transparent Wayland sidebar

- Correct sidebar CPU, RAM, GPU, Drives and Network icons appearing as filled
  white blocks in the v0.0.17 screenshot.
- Render icon outlines with Qt Quick's built-in geometric primitives on the
  layer-shell surface rather than the PNG image texture. The existing bundled
  SVG/PNG art and Settings-tab icons remain unchanged.
- Preserve icon placement, 12–36px sizing, live graphs, settings, monitoring,
  KWin docking, reserved space and bottom panel clearance.
- No new system dependencies. Requires visual validation on WReX.

# v0.0.17 — Fix QML screen-geometry errors

- Replace the unsupported `screen.availableGeometry.width/height` accesses with
  the valid QML `Window.screen.width/height` properties, guarded for Wayland
  screen initialization. Eliminates the Settings-window errors logged on show/hide.
- Retain the v0.0.16 960 × 1160 logical pixel opening/minimum behaviour on
  sufficiently large displays, including the existing screen-size fallback.
- Update version labels only; no sensor, hardware settings, taskbar or dock changes.

# v0.0.16 — Restore roomy Settings size reliably on Wayland

- Fix the v0.0.15 Settings-window regression that opened at around 520px wide when Wayland initially reported an empty `screen.availableGeometry`.
- Open Settings at least 960 × 1160 logical pixels on displays large enough for it, with the Appearance tab determining a taller minimum when needed.
- Correct invalid/undersized stored Settings dimensions on load. Restore screen-clamped dimensions after the window receives its screen; never persist initial compositor geometry.
- Allow resizing above the minimum and remember the chosen width and height; on smaller screens clamp the window to the available desktop and retain scrollable content.
- Preserve dark Settings tabs, bundled icon rendering, monitoring, reserved workspace, and taskbar clearance without modification.

Requires a new build and live test on WReX. Settings size applies only to the configuration window—not the docked sidebar.
