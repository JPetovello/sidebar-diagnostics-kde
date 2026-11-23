# v0.0.3 WReX docking and appearance acceptance checklist

**Important:** Use WReX only (`hostname -s` must read `SubaruWRX`). Close any running older Sidebar Diagnostics process first. This test does not change KDE panel settings or install anything.

## Precondition

- `./scripts/build-local.sh` succeeds; parser and docking geometry tests pass.
- CMake reports `LayerShellQt found` (otherwise **STOP**: no docking support is compiled).
- KDE Wayland session is active.

## Test 1 — non-reserving layer surface

`./scripts/run-local.sh --layer-shell --edge right --width 340 --no-reserve-space --no-public-ip`

Check: window is frameless and anchored to the selected monitor's right edge, stretches full height, and Options → Close app works. Overlay may cover content, by design. If the shell/compositor does not allow this, capture the log; do not change desktop configuration to force it.

## Test 2 — exclusive zone

Close test 1. Then run:

`./scripts/run-local.sh --layer-shell --edge right --width 340 --reserve-space --no-public-ip`

Check: a maximized window on **the same target display** ends at the left boundary of the 340-logical-pixel dock. Verify that maximized windows do not overlap. A different monitor should stay usable. Do not claim success solely because the dock appears at the edge.

## Test 3 — adjustable width

Options → move width slider from 340 to 420 then 260. Check that both the dock and maximized window boundary move accordingly. Record any blank gaps, flicker, bouncing, or missing exclusive-zone updates. Exit via Options → Close app.

## Test 4 — selection and recovery

Repeat on the other monitor, right then left edge, accounting for KDE panels. Record the display name and index. Test disconnect/reconnect only when convenient; hotplug is not yet robustly implemented. If anything looks wrong, close the application; do not use privileged commands or change Plasma settings.

## Report back

- CMake LayerShellQt detected? yes/no
- Which display and edge used?
- Does the dock cover the monitor full height?
- Does a maximized window stop at the sidebar boundary?
- Does changing width move the reserved boundary?
- Any terminal errors or missing QML plugins?

## Already resolved dependency

WReX has the matching Ubuntu 26.04 `liblayershellqtinterface-dev` installed, and v0.0.2 linked against LayerShellQt successfully. No further dependency installation is expected for this iteration.

## Confirmed v0.0.2 result (2026-11-23)

The user confirmed the sidebar docks on the right and KWin prevents maximized windows from overlapping its reserved area. v0.0.3 must retain this behaviour while applying background alpha and exact width control.

## v0.0.3 additional acceptance checks

1. With a reserved right-edge dock, open Options and enter `347` in Exact width. Press Enter. Check that the dock is exactly 347 logical pixels wide, the 347 value is displayed, and maximized application boundaries move with it. Try invalid input (e.g., `700`) and verify the dock retains its prior width.
2. Drag the slider slowly. The sidebar should not continuously resize during the drag; it should change width on release, in 5-pixel steps.
3. Switch the background in Options between Solid bar, Translucent bar, and Floating cards. In Floating cards mode, verify the desktop wallpaper is visible between individual cards *without* maximized windows entering the reserved zone.
4. In Translucent bar mode, adjust background opacity. Adjust card opacity separately in all modes; check text legibility and avoid confusing a transparent bar with click-through input.
5. Close using Options → Close app and relaunch. Check that exact width, opacity, appearance mode, edge, screen, and reservation choices persist.
6. If the QML interface fails to load or window appears opaque even in Floating cards mode, capture the terminal output and screenshot; do not change KDE settings as a workaround.
