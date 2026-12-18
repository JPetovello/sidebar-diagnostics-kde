#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the guarded release workflow with fake tools in disposable source trees."""

import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


SOURCE = Path(__file__).resolve().parents[1]
DEFAULT_EMAIL = "59028744+JPetovello@users.noreply.github.com"
OVERRIDE_EMAIL = "release@example.invalid"
DEB = "fixture.deb"
ARCHIVE = "sidebar-diagnostics-kde-1.2.3.tar.gz"

FAKE_TOOL = r"""
import hashlib
import os
from pathlib import Path
import sys

tool = Path(sys.argv[0]).name
args = sys.argv[1:]
if tool == "hostname":
    if args != ["-s"]:
        sys.exit("expected the short hostname query")
    print(os.environ["FIXTURE_HOST"])
    sys.exit()

root = Path(os.environ["FIXTURE_ROOT"])
failure = os.environ["FIXTURE_FAILURE"]
with (root / "tools.log").open("a") as log:
    print(tool, *args, file=log)

if tool == "cmake" and failure == "build" and args[0] == "--build":
    (Path(args[1]) / "compiler.log").write_text("partial build\n")
    sys.exit("fixture compiler failure")

if tool == "cpack":
    attempt = Path.cwd()
    (attempt / "staged-inode").write_text(str(attempt.stat().st_ino))
    runtime = root / ".runtime"
    candidate = runtime / "release-candidate-v123"
    if os.path.lexists(candidate):
        sys.exit("candidate exists before staging finished")
    if failure == "artifact-symlink":
        Path("packages").symlink_to(root / "outside", target_is_directory=True)
    if failure == "late-candidate":
        candidate.mkdir()
    if failure == "late-candidate-symlink":
        candidate.symlink_to(root / "outside", target_is_directory=True)
    out = Path(args[args.index("-B") + 1])
    package = out / "fixture.deb"
    package.write_bytes(b"synthetic DEB\n")
    digest = hashlib.sha256(package.read_bytes()).hexdigest()
    package.with_suffix(".deb.sha256").write_text(f"{digest}  {package.name}\n")
    if failure == "late-runtime-symlink":
        runtime.rename(root / "displaced-runtime")
        runtime.symlink_to(root / "outside", target_is_directory=True)
    if failure == "cpack":
        sys.exit("fixture CPack failure")

if tool == "dpkg-deb":
    dependencies = "layer-shell-qt, qt6-wayland, liblayershellqtinterface6 (>= 6.0)"
    maintainer = f'Jeff Petovello <{os.environ["FIXTURE_EMAIL"]}>'
    if args[0] == "--contents":
        print("usr/bin/sidebar-diagnostics-kde")
        print("usr/share/applications/io.github.jpetovello.SidebarDiagnostics.desktop")
        print("usr/share/licenses/sidebar-diagnostics-kde/LICENSE")
        print("usr/share/doc/sidebar-diagnostics-kde/copyright")
    elif len(args) == 2:
        print(f"Version: 1.2.3\nMaintainer: {maintainer}\nDepends: {dependencies}")
    else:
        print({"Version": "1.2.3", "Maintainer": maintainer, "Depends": dependencies}[args[2]])
"""


class ReleaseStagingTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix=".release-regression-", dir=SOURCE)
        self.addCleanup(temporary.cleanup)
        self.home = Path(temporary.name) / "home"
        self.development = self.home / "development"
        self.root = self.development / "sidebar-diagnostics-qualification/source"
        self.root.mkdir(parents=True)
        self.runtime = self.root / ".runtime"
        self.candidate = self.runtime / "release-candidate-v123"
        self.outside = self.root / "outside"
        self.outside.mkdir()
        (self.outside / "evidence").write_text("keep\n")

        packaging = self.root / "packaging"
        packaging.mkdir()
        self.script = packaging / "build-release-wrex.sh"
        shutil.copyfile(SOURCE / "packaging" / self.script.name, self.script)
        shutil.copyfile(SOURCE / "packaging/make-source-archive.py", packaging / "make-source-archive.py")
        (packaging / "validate-deb-payload.py").touch()
        (packaging / "source-files.txt").write_text("CMakeLists.txt\n")
        (self.root / "CMakeLists.txt").write_text("project(SidebarDiagnosticsKDE VERSION 1.2.3 LANGUAGES CXX)\n")
        (self.root / "tests").mkdir()
        (self.root / "tests/test_deb_payload.py").touch()
        self.bin = self.home / "bin"
        self.bin.mkdir()
        for name in ("hostname", "cmake", "ctest", "cpack", "dpkg-deb", "ninja"):
            tool = self.bin / name
            tool.write_text(f"#!{sys.executable}\n{FAKE_TOOL}")
            tool.chmod(0o700)

    def run_release(self, *, email=DEFAULT_EMAIL, override=None, failure="",
                    host="SubaruWRX", cwd=None, script=None):
        if cwd is None:
            cwd = self.root
        if script is None:
            script = self.script.relative_to(self.root)
        env = os.environ.copy()
        env.pop("SIDEBAR_MAINTAINER_EMAIL", None)
        env.update(
            PATH=f"{self.bin}{os.pathsep}{os.defpath}",
            HOME=str(self.home),
            PWD=str(cwd),
            FIXTURE_ROOT=str(cwd),
            FIXTURE_HOST=host,
            FIXTURE_EMAIL=email,
            FIXTURE_FAILURE=failure,
        )
        if override is not None:
            env["SIDEBAR_MAINTAINER_EMAIL"] = override
        return subprocess.run(["bash", str(script)], cwd=cwd, env=env,
                              capture_output=True, text=True, timeout=20)

    def assert_failed(self, result, message):
        output = result.stdout + result.stderr
        self.assertNotEqual(result.returncode, 0, output)
        self.assertIn(message, output)
        self.assertNotIn("WReX RELEASE CANDIDATE BUILT", output)

    def failed_attempts(self):
        return sorted(self.runtime.glob(".release-attempt-v123.*"))

    def assert_published(self, result):
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        artifacts = self.candidate / "packages"
        self.assertEqual({p.name for p in artifacts.iterdir()}, {DEB, DEB + ".sha256", ARCHIVE})
        digest = hashlib.sha256((artifacts / DEB).read_bytes()).hexdigest()
        self.assertEqual((artifacts / (DEB + ".sha256")).read_text(), f"{digest}  {DEB}\n")
        self.assertTrue((self.candidate / "build.log").is_file())
        self.assertTrue((self.candidate / "deb-contents.txt").is_file())
        self.assertTrue((self.candidate / "deb-control.txt").is_file())
        self.assertEqual(self.candidate.stat().st_ino, int((self.candidate / "staged-inode").read_text()))
        self.assertIn(str(artifacts), result.stdout)

    def assert_guard_refused(self, result, message):
        self.assert_failed(result, message)
        self.assertEqual(result.returncode, 2)
        self.assertFalse(self.runtime.exists())
        self.assertFalse((self.root / "tools.log").exists())

    def test_authoritative_source_path(self):
        authoritative = self.development / "sidebar-diagnostics-linux"
        self.root.rename(authoritative)
        result = self.run_release(cwd=authoritative)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(str(authoritative / ".runtime/release-candidate-v123/packages"), result.stdout)

    def test_qualification_source_path(self):
        self.assert_published(self.run_release(script=self.script))

    def test_wrong_hostname_at_qualification_path(self):
        self.assert_guard_refused(self.run_release(host="DifferentHost"), "WReX / SubaruWRX")

    def test_arbitrary_physical_source_paths(self):
        for path in (self.development / "sidebar-diagnostics-linux-copy",
                     self.root / "nested",
                     self.root.parent / "source-copy"):
            with self.subTest(path=path):
                layout = path / "packaging"
                layout.mkdir(parents=True)
                shutil.copyfile(self.script, layout / self.script.name)
                self.assert_guard_refused(self.run_release(cwd=path), "approved source path")
                self.assertFalse((path / ".runtime").exists())
                self.assertFalse((path / "tools.log").exists())

    def test_symlinked_source_path_components(self):
        authoritative = self.development / "sidebar-diagnostics-linux"
        authoritative.symlink_to(self.root, target_is_directory=True)
        parent_alias = self.home / "development-alias"
        parent_alias.symlink_to(self.development, target_is_directory=True)
        relative_script = self.script.relative_to(self.root)
        for script in (authoritative / relative_script,
                       parent_alias / self.script.relative_to(self.development)):
            with self.subTest(script=script):
                self.assert_guard_refused(self.run_release(script=script), "symlink in the release script path")
        self.assert_guard_refused(self.run_release(cwd=authoritative), "symlink in the release script path")

    def test_symlink_before_parent_component(self):
        real_directory = self.root / "directory"
        real_directory.mkdir()
        (self.root / "alias").symlink_to(real_directory, target_is_directory=True)
        self.assert_guard_refused(self.run_release(script="alias/../packaging/build-release-wrex.sh"),
                                  "symlink in the release script path")

    def test_symlinked_packaging_directory_and_script(self):
        script_alias = self.script.with_name("release-alias.sh")
        script_alias.symlink_to(self.script.name)
        self.assert_guard_refused(self.run_release(script=script_alias), "symlink in the release script path")

        packaging = self.script.parent
        moved = self.root / "real-packaging"
        packaging.rename(moved)
        packaging.symlink_to(moved, target_is_directory=True)
        self.assert_guard_refused(self.run_release(), "symlink in the release script path")

    def test_exact_default_and_refusal_to_overwrite(self):
        self.assert_published(self.run_release())
        evidence = self.candidate / "deb-control.txt"
        previous = evidence.read_bytes()
        self.assertIn(f"Jeff Petovello <{DEFAULT_EMAIL}>".encode(), previous)
        self.assert_failed(self.run_release(email=OVERRIDE_EMAIL), "destination already exists")
        self.assertEqual(evidence.read_bytes(), previous)
        self.assertEqual(self.failed_attempts(), [])

    def test_exact_override(self):
        self.assert_published(self.run_release(email=OVERRIDE_EMAIL, override=OVERRIDE_EMAIL))
        self.assertIn(f"-DSIDEBAR_MAINTAINER_EMAIL={OVERRIDE_EMAIL}", (self.root / "tools.log").read_text())

    def test_unexpected_maintainers(self):
        for email, override in ((OVERRIDE_EMAIL, None), (DEFAULT_EMAIL.lower(), None),
                                (DEFAULT_EMAIL, OVERRIDE_EMAIL)):
            with self.subTest(email=email, override=override):
                self.assert_failed(self.run_release(email=email, override=override),
                                   "maintainer differs from the expected contact")
                self.assertFalse(self.candidate.exists())
        self.assertEqual(len(self.failed_attempts()), 3)
        for attempt in self.failed_attempts():
            self.assertTrue((attempt / "deb-control.txt").is_file())
            self.assertTrue((attempt / "cpack" / DEB).is_file())

    def test_empty_override(self):
        self.assert_failed(self.run_release(override=""), "maintainer override must not be empty")
        self.assertFalse(self.runtime.exists())

    def test_failed_build_and_cpack_evidence_survive_retry(self):
        self.assert_failed(self.run_release(failure="build"), "fixture compiler failure")
        self.assertFalse(self.candidate.exists())
        build_attempt, = self.failed_attempts()
        self.assertIn("fixture compiler failure", (build_attempt / "build.log").read_text())
        self.assertEqual((build_attempt / "build/compiler.log").read_text(), "partial build\n")
        self.assert_failed(self.run_release(failure="cpack"), "fixture CPack failure")
        self.assertFalse(self.candidate.exists())
        cpack_attempt, = set(self.failed_attempts()) - {build_attempt}
        self.assertIn("fixture CPack failure", (cpack_attempt / "build.log").read_text())
        self.assertTrue((cpack_attempt / "cpack" / DEB).is_file())

        self.assert_published(self.run_release())
        self.assertEqual(set(self.failed_attempts()), {build_attempt, cpack_attempt})

    def test_source_archive_failure_leaves_candidate_unpublished(self):
        (self.root / "packaging/source-files.txt").write_text("missing-file\n")
        self.assert_failed(self.run_release(), "Missing or non-regular source file")
        self.assertFalse(self.candidate.exists())
        attempt, = self.failed_attempts()
        self.assertTrue((attempt / "cpack" / DEB).is_file())
        self.assertTrue((attempt / "deb-control.txt").is_file())
        self.assertFalse((attempt / "packages" / ARCHIVE).exists())

    def test_existing_empty_candidate(self):
        self.candidate.mkdir(parents=True)
        self.assert_failed(self.run_release(), "destination already exists")
        self.assertEqual(list(self.candidate.iterdir()), [])
        self.assertFalse((self.root / "tools.log").exists())

    def test_late_candidate_is_never_replaced(self):
        self.assert_failed(self.run_release(failure="late-candidate"), "Cannot publish release candidate")
        self.assertEqual(list(self.candidate.iterdir()), [])
        attempt, = self.failed_attempts()
        self.assertTrue((attempt / "packages" / ARCHIVE).is_file())

    def test_late_candidate_symlink_is_never_replaced(self):
        result = self.run_release(failure="late-candidate-symlink")
        self.assert_failed(result, "Cannot publish release candidate")
        self.assertEqual(self.candidate.readlink(), self.outside)
        self.assertEqual(list(self.outside.iterdir()), [self.outside / "evidence"])
        attempt, = self.failed_attempts()
        self.assertTrue((attempt / "packages" / ARCHIVE).is_file())

    def test_runtime_redirected_during_staging(self):
        result = self.run_release(failure="late-runtime-symlink")
        self.assert_failed(result, "Unexpected artifact directory redirection")
        self.assertEqual(self.runtime.readlink(), self.outside)
        self.assertEqual(list(self.outside.iterdir()), [self.outside / "evidence"])
        displaced = self.root / "displaced-runtime"
        attempt, = displaced.glob(".release-attempt-v123.*")
        self.assertTrue((attempt / "cpack" / DEB).is_file())
        self.assertFalse((displaced / self.candidate.name).exists())

    def test_runtime_and_candidate_symlinks(self):
        for path, message in ((self.runtime, "unsafe runtime directory"),
                              (self.candidate, "destination already exists")):
            path.parent.mkdir(exist_ok=True)
            for target in (self.outside, self.outside / "missing"):
                with self.subTest(path=path, target=target):
                    path.symlink_to(target, target_is_directory=True)
                    self.assert_failed(self.run_release(), message)
                    self.assertEqual(path.readlink(), target)
                    self.assertEqual(list(self.outside.iterdir()), [self.outside / "evidence"])
                    path.unlink()
        self.assertFalse((self.root / "tools.log").exists())

    def test_artifact_destination_symlink(self):
        self.assert_failed(self.run_release(failure="artifact-symlink"), "fresh artifact directory")
        self.assertFalse(self.candidate.exists())
        attempt, = self.failed_attempts()
        self.assertEqual((attempt / "packages").readlink(), self.outside)
        self.assertEqual(list(self.outside.iterdir()), [self.outside / "evidence"])
        self.assertTrue((attempt / "deb-control.txt").is_file())


if __name__ == "__main__":
    unittest.main()
