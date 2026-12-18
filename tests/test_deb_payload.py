#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the DEB validator with synthetic tar metadata."""

from copy import copy
import io
from pathlib import Path, PurePosixPath
import runpy
import tarfile
import unittest


validate_payload = runpy.run_path(
    str(Path(__file__).resolve().parents[1] / "packaging/validate-deb-payload.py")
)["validate_payload"]

APP = "usr/bin/sidebar-diagnostics-kde"
DESKTOP = "usr/share/applications/io.github.jpetovello.SidebarDiagnostics.desktop"
COPYRIGHT = "usr/share/doc/sidebar-diagnostics-kde/copyright"


def archive(members, *, archive_format=tarfile.GNU_FORMAT):
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w", format=archive_format) as bundle:
        for member in members:
            bundle.addfile(member, io.BytesIO(b"fixture\n") if member.size else None)
    stream.seek(0)
    return stream


def entries(*, preview=False):
    paths = [
        APP,
        DESKTOP,
        *(f"usr/share/icons/hicolor/{size}/apps/io.github.jpetovello.SidebarDiagnostics.png"
          for size in ("16x16", "24x24", "32x32", "48x48", "64x64", "128x128", "256x256", "512x512")),
    ]
    if not preview:
        paths += [
            COPYRIGHT,
            "usr/share/doc/sidebar-diagnostics-kde/NOTICE",
            "usr/share/licenses/sidebar-diagnostics-kde/LICENSE",
        ]
    directories = {str(parent) for path in paths for parent in PurePosixPath(path).parents}
    members = {}
    for name in sorted(directories):
        member = tarfile.TarInfo("./" if name == "." else "./" + name)
        member.type = tarfile.DIRTYPE
        member.mode = 0o755
        members[name] = member
    for name in paths:
        member = tarfile.TarInfo("./" + name)
        member.mode = 0o755 if name == APP else 0o644
        member.size = len(b"fixture\n")
        members[name] = member
    return members


class DebPayloadTest(unittest.TestCase):
    def test_release_payload(self):
        for archive_format in (tarfile.GNU_FORMAT, tarfile.USTAR_FORMAT):
            with self.subTest(archive_format=archive_format):
                validate_payload(archive(entries().values(), archive_format=archive_format))

    def test_preview_payload(self):
        members = entries(preview=True)
        validate_payload(archive(members.values()), preview=True)
        with self.assertRaisesRegex(ValueError, "Missing payload.*copyright"):
            validate_payload(archive(members.values()))
        with self.assertRaisesRegex(ValueError, "Unexpected payload entry"):
            validate_payload(archive(entries().values()), preview=True)

    def test_wrong_modes(self):
        for name, mode, expected in [
            (".", 0o700, "0755"),
            ("usr/share", 0o775, "0755"),
            (APP, 0o644, "0755"),
            (APP, 0o4755, "0755"),
            (DESKTOP, 0o755, "0644"),
            (COPYRIGHT, 0o600, "0644"),
        ]:
            with self.subTest(name=name, mode=mode):
                members = entries()
                members[name].mode = mode
                with self.assertRaisesRegex(ValueError, f"expected {expected}"):
                    validate_payload(archive(members.values()))

    def test_numeric_ownership(self):
        for name, field in (("usr", "uid"), (APP, "gid"), (DESKTOP, "uid")):
            with self.subTest(name=name, field=field):
                members = entries()
                members[name].uname = members[name].gname = "root"
                setattr(members[name], field, 1000)
                with self.assertRaisesRegex(ValueError, "numeric ownership 0:0"):
                    validate_payload(archive(members.values()))

    def test_unexpected_types(self):
        for kind in (tarfile.SYMTYPE, tarfile.LNKTYPE, tarfile.FIFOTYPE,
                     tarfile.CHRTYPE, tarfile.BLKTYPE):
            with self.subTest(kind=kind):
                members = entries()
                members[APP].type = kind
                members[APP].size = 0
                with self.assertRaisesRegex(ValueError, "Unexpected tar entry type"):
                    validate_payload(archive(members.values()))

    def test_extended_tar_header(self):
        members = entries()
        members[APP].pax_headers = {"path": "./" + APP}
        with self.assertRaisesRegex(ValueError, "Unexpected tar entry type"):
            validate_payload(archive(members.values(), archive_format=tarfile.PAX_FORMAT))

    def test_duplicate_normalized_paths(self):
        for name in (APP, "usr/bin", "."):
            with self.subTest(name=name):
                members = entries()
                duplicate = copy(members[name])
                duplicate.name = name
                with self.assertRaisesRegex(ValueError, "Duplicate payload entry"):
                    validate_payload(archive([*members.values(), duplicate]))

    def test_unsafe_paths(self):
        for path in ("/" + APP, "../" + APP, "usr/bin/../bin/sidebar-diagnostics-kde",
                     "././" + APP, APP.replace("/", "//"), APP.replace("/", "\\")):
            with self.subTest(path=path):
                members = entries()
                members[APP].name = path
                with self.assertRaisesRegex(ValueError, "Unsafe payload path"):
                    validate_payload(archive(members.values()))

    def test_unexpected_and_missing_paths(self):
        members = entries()
        members[APP].name = "usr/bin/unexpected"
        with self.assertRaisesRegex(ValueError, "Unexpected payload entry"):
            validate_payload(archive(members.values()))
        for name in (APP, "usr/share"):
            with self.subTest(name=name):
                members = entries()
                del members[name]
                with self.assertRaisesRegex(ValueError, "Missing payload entries"):
                    validate_payload(archive(members.values()))

    def test_truncated_and_trailing_data(self):
        members = entries()
        payload = archive(members.values()).getvalue()
        data_blocks = sum(1 + bool(member.size) for member in members.values())
        with self.assertRaisesRegex(ValueError, "Truncated payload entry"):
            validate_payload(io.BytesIO(payload[:(data_blocks - 1) * 512]))
        with self.assertRaisesRegex(ValueError, "Missing second tar end block"):
            validate_payload(io.BytesIO(payload[:(data_blocks + 1) * 512]))
        with self.assertRaisesRegex(ValueError, "Unexpected data after tar end blocks"):
            validate_payload(io.BytesIO(payload + b"extra"))


if __name__ == "__main__":
    unittest.main()
