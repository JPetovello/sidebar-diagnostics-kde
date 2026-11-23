#!/usr/bin/env python3
"""Guarded, project-only WReX upgrade from v0.0.2 to v0.0.3.

Example: unzip -p ~/Downloads/sidebar-diagnostics-linux-0.0.3.zip \
    sidebar-diagnostics-linux-0.0.3/scripts/upgrade-from-v0.0.2.py \
    | python3 - ~/Downloads/sidebar-diagnostics-linux-0.0.3.zip \
      ~/development/sidebar-diagnostics-linux

Writes only validated source files inside the existing project. Refuses local edits.
The v0.0.2 CMakeLists.txt with the previously applied NO_IMPORT_SCAN fix
is explicitly supported, without accepting arbitrary local changes.
"""
import hashlib
import json
import os
from pathlib import Path
import socket
import sys
import tempfile
import zipfile

PREFIX = 'sidebar-diagnostics-linux-0.0.3/'
MANIFEST = PREFIX + 'upgrade-manifest-v0.0.3.json'


def sha(content):
    return hashlib.sha256(content).hexdigest()


def fail(message):
    raise SystemExit('Upgrade stopped safely: ' + message)


def main():
    if len(sys.argv) != 3:
        fail('expected ZIP archive path and target project path')
    if socket.gethostname().split('.')[0] != 'SubaruWRX':
        fail('wrong host: this updater runs only on SubaruWRX')
    expected = Path.home() / 'development' / 'sidebar-diagnostics-linux'
    target = Path(sys.argv[2]).expanduser()
    if target.is_symlink() or not target.is_dir() or target.resolve() != expected.resolve():
        fail('target must be the real ~/development/sidebar-diagnostics-linux directory')
    archive = Path(sys.argv[1]).expanduser()
    if not archive.is_file():
        fail('archive not found')
    with zipfile.ZipFile(archive) as package:
        manifest = json.loads(package.read(MANIFEST))
        if manifest.get('from_version') != '0.0.2' or manifest.get('to_version') != '0.0.3':
            fail('manifest version mismatch')
        pending = []
        for relative, hashes in sorted(manifest['files'].items()):
            rel = Path(relative)
            if rel.is_absolute() or '..' in rel.parts or not rel.parts:
                fail('unsafe relative path: ' + relative)
            destination = target / rel
            # Never follow a preexisting symlink in the project tree.
            parent = destination.parent
            while parent != target:
                if parent.is_symlink():
                    fail('symlinked project subdirectory: ' + str(parent))
                parent = parent.parent
            if destination.is_symlink() or (destination.exists() and not destination.is_file()):
                fail('unexpected file type: ' + relative)
            try:
                replacement = package.read(PREFIX + relative)
            except KeyError:
                fail('missing archive entry: ' + relative)
            if sha(replacement) != hashes['new_sha256']:
                fail('archive payload checksum mismatch: ' + relative)
            if destination.exists():
                actual = sha(destination.read_bytes())
                if actual == hashes['new_sha256']:
                    continue  # no changes needed for this file
                old_hashes = hashes['old_sha256']
                if actual not in old_hashes:
                    fail('locally modified file: ' + relative + '; no files changed')
            elif hashes['old_sha256']:
                fail('expected v0.0.2 source file is missing: ' + relative)
            pending.append((destination, replacement, hashes['executable']))
        if not pending:
            print('Already upgraded to v0.0.3; no source changes needed.')
            return
        print('Checksums verified; applying', len(pending), 'source-only project changes.')
        for destination, replacement, executable in pending:
            destination.parent.mkdir(parents=True, exist_ok=True)
            fd, tmp = tempfile.mkstemp(prefix='.sd-v003-', dir=destination.parent)
            try:
                with os.fdopen(fd, 'wb') as out:
                    out.write(replacement)
                    out.flush()
                    os.fsync(out.fileno())
                os.chmod(tmp, 0o755 if executable else 0o644)
                os.replace(tmp, destination)
            finally:
                if os.path.exists(tmp):
                    os.unlink(tmp)
        print('Project source upgraded to v0.0.3:', target)
        print('Existing build/, .runtime/, .updates/ and unrelated files preserved.')
        print('Next: ./scripts/build-local.sh')


if __name__ == '__main__':
    main()
