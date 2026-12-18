#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the installed payload metadata in a Sidebar Diagnostics DEB."""

import argparse
from pathlib import Path, PurePosixPath
import subprocess
import tarfile


APP = "usr/bin/sidebar-diagnostics-kde"
FILE_MODES = {
    APP: 0o755,
    "usr/share/applications/io.github.jpetovello.SidebarDiagnostics.desktop": 0o644,
    **{
        f"usr/share/icons/hicolor/{size}x{size}/apps/io.github.jpetovello.SidebarDiagnostics.png": 0o644
        for size in (16, 24, 32, 48, 64, 128, 256, 512)
    },
}
RELEASE_DOCUMENTS = {
    "usr/share/doc/sidebar-diagnostics-kde/copyright": 0o644,
    "usr/share/doc/sidebar-diagnostics-kde/NOTICE": 0o644,
    "usr/share/licenses/sidebar-diagnostics-kde/LICENSE": 0o644,
}
BLOCK = tarfile.BLOCKSIZE
END = bytes(BLOCK)


def validate_payload(stream, *, preview=False):
    files = FILE_MODES if preview else FILE_MODES | RELEASE_DOCUMENTS
    directories = {str(parent) for name in files for parent in PurePosixPath(name).parents}
    required = set(files) | (directories - {"."})
    seen = set()
    while (header := stream.read(BLOCK)) != END:
        # Read individual headers so extension and sparse records cannot be
        # silently applied or skipped by a tar reader.
        member = tarfile.TarInfo.frombuf(header, "utf-8", "surrogateescape")
        kind = header[156:157]
        if (kind not in (tarfile.DIRTYPE, tarfile.REGTYPE, tarfile.AREGTYPE)
                or kind != member.type or member.linkname):
            raise ValueError(f"Unexpected tar entry type for {member.name!r}")
        is_directory = kind == tarfile.DIRTYPE

        name = member.name.removeprefix("./")
        if member.name != "." or not is_directory:
            if any(part in ("", ".", "..") for part in name.split("/")) or "\\" in name:
                raise ValueError(f"Unsafe payload path: {member.name!r}")
        if name in seen:
            raise ValueError(f"Duplicate payload entry: {name!r}")
        seen.add(name)

        expected_mode = (0o755 if name in directories else None) if is_directory else files.get(name)
        if expected_mode is None:
            raise ValueError(f"Unexpected payload entry: {name!r}")
        if (member.uid, member.gid) != (0, 0):
            raise ValueError(f"{name!r} must have numeric ownership 0:0")
        if member.mode != expected_mode:
            raise ValueError(f"{name!r} has mode {member.mode:04o}, expected {expected_mode:04o}")
        if member.size < 0 or (is_directory and member.size != 0):
            raise ValueError(f"Invalid payload size for {name!r}")

        remaining = (member.size + BLOCK - 1) // BLOCK * BLOCK
        while remaining:
            chunk = stream.read(min(remaining, 64 * 1024))
            if not chunk:
                raise ValueError(f"Truncated payload entry: {name!r}")
            remaining -= len(chunk)

    if stream.read(BLOCK) != END:
        raise ValueError("Missing second tar end block")
    while padding := stream.read(64 * 1024):
        if len(padding) % BLOCK or padding.strip(b"\0"):
            raise ValueError("Unexpected data after tar end blocks")
    if missing := required - seen:
        raise ValueError(f"Missing payload entries: {', '.join(sorted(missing))}")


def validate_deb(package, *, preview=False):
    command = ["dpkg-deb", "--fsys-tarfile", str(package.resolve())]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        try:
            validate_payload(process.stdout, preview=preview)
        except (OSError, ValueError, tarfile.TarError):
            process.kill()
            raise
        status = process.wait()
    if status:
        raise ValueError(f"dpkg-deb could not read the payload (exit {status})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", action="store_true", help="expect the legacy preview payload")
    parser.add_argument("package", type=Path)
    args = parser.parse_args()
    try:
        validate_deb(args.package, preview=args.preview)
    except (OSError, ValueError, tarfile.TarError) as error:
        parser.exit(1, f"STOP: DEB payload validation failed: {error}\n")
    print("DEB payload permissions, ownership and paths verified.")


if __name__ == "__main__":
    main()
