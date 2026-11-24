#!/usr/bin/env python3
"""Opt-in, per-user KDE application icon/launcher for WReX development.

Install only under ~/.local/share, never system-wide. Refuse collisions rather
than overwrite existing desktop entries/icons. This script does not execute
an executable or update packages; it only registers the existing built app.
"""
import os
import socket
import struct
import sys
import tempfile
from pathlib import Path

APP_ID = "io.github.jpetovello.SidebarDiagnostics"
SIZES = (16, 24, 32, 48, 64, 128, 256, 512)


def stop(message):
    raise SystemExit("STOP: " + message)


def safe_png(path, size):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n" or len(data) < 33:
        stop("invalid icon PNG: " + str(path))
    if struct.unpack(">II", data[16:24]) != (size, size):
        stop("wrong icon dimensions: " + str(path))
    return data


def main():
    if len(sys.argv) != 2 or sys.argv[1] != "--install":
        stop("usage: register-app-icon-local.py --install")
    if socket.gethostname().split(".")[0] != "SubaruWRX" or os.geteuid() == 0:
        stop("only non-root WReX/SubaruWRX is allowed")
    project = Path.home() / "development" / "sidebar-diagnostics-linux"
    if (project.is_symlink() or not project.is_dir()
            or Path(__file__).resolve() != project / "scripts/register-app-icon-local.py"):
        stop("unexpected project/script location")
    if not (project / "build/sidebar-diagnostics-kde").is_file():
        stop("application not built; first run scripts/build-local.sh")

    data_home = Path.home() / ".local/share"
    desktop = data_home / "applications" / (APP_ID + ".desktop")
    content = """[Desktop Entry]
Type=Application
Name=Sidebar Diagnostics for KDE Plasma
GenericName=Hardware Monitor
Comment=KDE Plasma system-monitoring sidebar
Exec={run_script} --layer-shell --reserve-space --edge right --no-public-ip
TryExec={binary}
Icon={app_id}
Terminal=false
StartupNotify=true
Categories=System;Monitor;
""".format(run_script=project / "scripts/run-local.sh",
           binary=project / "build/sidebar-diagnostics-kde", app_id=APP_ID)

    targets = {desktop: content.encode("utf-8")}
    for size in SIZES:
        src = project / "icons/app" / ("icon-%d.png" % size)
        if src.is_symlink() or not src.is_file():
            stop("icon missing or unsafe: " + str(src))
        dest = data_home / ("icons/hicolor/%dx%d/apps/%s.png" % (size, size, APP_ID))
        targets[dest] = safe_png(src, size)

    # Preflight every target before making any user-local changes.
    for path, data in targets.items():
        if path.is_symlink() or (path.exists() and (not path.is_file() or path.read_bytes() != data)):
            stop("existing different user file, refusing to overwrite: " + str(path))
        parent = path.parent
        while parent != data_home.parent:
            if parent.is_symlink():
                stop("symlinked user-local directory: " + str(parent))
            parent = parent.parent

    created = []
    temp_files = []
    try:
        for path, data in targets.items():
            if path.exists():
                continue
            path.parent.mkdir(parents=True, exist_ok=True)
            fd, tmp = tempfile.mkstemp(prefix=".sidebar-icon-", dir=path.parent)
            temp_files.append(tmp)
            with os.fdopen(fd, "wb") as f:
                f.write(data)
                f.flush()
                os.fsync(f.fileno())
            os.chmod(tmp, 0o644)
            # Preflight already denied collisions; don't overwrite any file
            # that appeared concurrently after preflight.
            if path.exists() or path.is_symlink():
                stop("new destination collision: " + str(path))
            os.link(tmp, path)
            created.append(path)
            os.unlink(tmp)
            temp_files.remove(tmp)
    except BaseException:
        for path in reversed(created):
            if path.exists():
                path.unlink()
        raise
    finally:
        for tmp in temp_files:
            if os.path.exists(tmp):
                os.unlink(tmp)
    print("PASS: User-local KDE launcher and hicolor icons registered")
    print("PASS: No system-wide files, KDE preferences or automatic updates modified")
    print("NOTE: Plasma may refresh its icon cache when the desktop entry is discovered")


if __name__ == "__main__":
    main()
