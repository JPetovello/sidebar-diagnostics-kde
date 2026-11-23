# v0.0.19 — Configurable section graphs (candidate)

- Add a Graphs tab with a global default colour, seven presets, a custom hex field and a native colour picker.
- Allow CPU, RAM, GPU, Drives and Network to override the graph colour or inherit the default.
- Add per-section/global graph visibility, 1–5 px line thickness and optional grid lines.
- Add 15 s, 30 s, 1 min, 5 min and 15 min history windows; retain up to 901 timestamped samples per sensor in bounded memory and render at most 240 points.
- Store graph settings in project-local `.runtime/config/graphs.ini`; add a ninth CTest suite.
- Preserve KDE docking, sensor identification, saved display names, typography and Settings geometry.
- Keep GitHub `main` unchanged until WReX build and live validation.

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
