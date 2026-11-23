# Architecture and boundaries — design v0.0.3

## Scope

Reimplement the practical capabilities of ArcadeRenegade/SidebarDiagnostics as a native KDE Plasma 6/Wayland application. Reproduce monitoring, graphs, configurable panels, alerts, per-adapter networking and proper screen-edge docking, without WPF, Wine, Conky or Windows APIs. This is a new implementation, not a translation of the Windows source.

## Components

- **Qt GUI and QML:** application window, per-sensor delegate, bounded history graph.
- **LocalSensors (C++ QAbstractListModel):** initial in-process polling of read-only Linux kernel files and filesystem APIs, with stable string sensor IDs and presentation role data.
- **ProcParsing:** deterministic pure parser helpers to test using fixtures without hardware access.
- **ExternalIp (Qt Network):** optional request to `https://api4.ipify.org` over HTTPS only; IPv4-only validation, 5-second timeout, manual refresh, 5-minute interval, last-known value on failure. Explicit `--no-public-ip` opt-out.
- **LayerShellQt (optional compile dependency):** real edge anchoring and requested KWin workspace reservation via exclusive zone, enabled on explicit `--layer-shell`. Both were validated on WReX with v0.0.2.
- **Future platform adapters:** KSystemStats/libksysguard provider, more robust AMD GPU sensor provider, network interface identity/configuration, persistent sensor mapping and history.

## v0.0.3 appearance and geometry

- Exact width accepts any whole number 220–600; slider moves in 5-pixel increments and commits on release so KWin is not repeatedly asked to resize during dragging.
- `DockController` persists `appearance/mode`, `appearance/backgroundOpacity`, and `appearance/cardOpacity` in project-local QSettings alongside `dock/*` entries; invalid stored values revert to defaults.
- Floating mode paints zero full-height background alpha but keeps individual cards independently tinted. This does not change the layer shell's exclusive zone or screen choice.
- Qt Quick's alpha buffer is requested before any window is created. Transparent rendering under KWin must be checked with real wallpaper and workspace reservation; Qt C++/QML tests have not been run in the packaging environment.

## Design constraints

- Application and build tools do not request elevated privileges.
- All development-generated files remain in the dedicated project folder.
- No external networking except the specific public-IP lookup chosen by the user.
- No automatic updates, telemetry, other network integrations or remote logging.
- Sensor unavailability must be explicit; no fabricated data.
- No installation or user-session configuration changes without fresh approval.
- Protect the rest of WReX's development repositories: scripts verify hostname + absolute project location.

## Important future technical decisions

1. **Stable sensor IDs:** avoid raw `/sys/class/hwmon/hwmonN` and DRM `cardN` names as stable identities; derive persistent IDs from physical device topology and identity where available. Handle hotplug and unavailable sensors.
2. **Core telemetry:** separate sensor backends and sampling from UI thread; avoid synchronous file I/O on a busy UI as scope grows.
3. **CPU semantics:** `/proc/stat` uses delta sampling and includes iowait as idle; verify semantics against Plasma System Monitor and tools on WReX.
4. **Network semantics:** per-interface counter deltas, detect reset/wrap, distinguish physical/virtual and links, handle hotplug and dormant adapters; allow user selection. Public IPv4 is distinct from local IPv4 and does not depend on UniFi.
5. **Disk semantics:** differentiate filesystem space, physical device read/write I/O and mounted filesystems, as the original Windows implementation does.
6. **KDE system statistics:** investigate libksysguard Sensor models and KSystemStats before adding more raw providers; compare readings and performance. Avoid imposing extra privileges.
7. **Wayland windowing:** layer-shell anchors/top/bottom, exclusive zones, monitor selection, multiple screens, KWin panel interaction, screen hotplug, scaling and screen DPI; test on actual installed KDE/LayerShellQt version. Wayland global hotkeys and click-through require individual validation.
8. **Graph rendering:** `Canvas` is only a small proof of concept; evaluate KQuickCharts before production graphing.
9. **Configuration:** eventual KConfig-based settings without writes outside the development directory during engineering; store application profiles under `./.runtime` until packaging is explicitly authorized.
10. **Performance:** measure on WReX first. Proposal: 1-second sampling, 60 samples/metric prototype, low CPU overhead; set memory/CPU limits from real data.

## Assumptions to validate

WReX preflight on 2026-11-23 confirmed Qt 6.10.2 and read-only CPU/memory/network/AMD GPU interfaces. v0.0.1 compiled and the user supplied a screenshot of populated live graphs. The v0.0.2 LayerShellQt implementation compiled and the user verified right-edge docking and maximized-window workspace reservation on WReX. v0.0.3 transparency and numeric-input UI await local validation. Root disk usage measures only `/`, not secondary drives. This prototype does not yet provide functional parity or a finished KDE UI.

## Development gates

- M0: preflight, availability inventory and standalone prototype, entirely in `~/development/sidebar-diagnostics-linux`.
- M1: verified local monitoring backend with tests, golden outputs, unavailable-sensor handling and resource measurements.
- M2: validated Wayland docking under KWin with both displays; no panel settings changed.
- M3: fully themed, configurable KDE/QML sidebar; graphs, persistence, alert rules and per-device selection.
- M4: functional parity audit, packaging decision and optional installation only if authorized.
