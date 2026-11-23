#!/usr/bin/env python3
"""WReX-only, hash-guarded v0.0.13 -> v0.0.14 source upgrade.

Only explicitly manifest-listed project source files are replaced. Any unexpected
source modification aborts before writes. No app settings or KDE files are edited.
"""
import hashlib
import json
import os
from pathlib import Path
import socket
import sys
import tempfile
import zipfile

PREFIX = 'sidebar-diagnostics-linux-0.0.14/'
MANIFEST = PREFIX + 'upgrade-manifest-v0.0.14.json'
ALLOWED_TOP = {'CMakeLists.txt', 'README.md', 'CHANGELOG.md',
               'src', 'qml', 'docs', 'tests', 'scripts', 'icons'}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def fail(message):
    raise SystemExit('Upgrade stopped safely: ' + message)


def main():
    if len(sys.argv) != 3:
        fail('expected archive path and project directory')
    if socket.gethostname().split('.')[0] != 'SubaruWRX':
        fail('wrong host: only WReX / SubaruWRX is allowed')
    project = Path(sys.argv[2]).expanduser()
    expected = Path.home() / 'development' / 'sidebar-diagnostics-linux'
    if (project.is_symlink() or not project.is_dir()
            or project.resolve() != expected.resolve()):
        fail('target must be ~/development/sidebar-diagnostics-linux')
    archive = Path(sys.argv[1]).expanduser()
    if archive.is_symlink() or not archive.is_file():
        fail('archive missing or symlinked')

    with zipfile.ZipFile(archive, 'r') as package:
        manifest = json.loads(package.read(MANIFEST))
        if manifest.get('from_version') != '0.0.13' or manifest.get('to_version') != '0.0.14':
            fail('manifest version mismatch')
        changes = []
        for relative, hashes in sorted(manifest['files'].items()):
            rel = Path(relative)
            if (not rel.parts or rel.is_absolute() or '..' in rel.parts
                    or rel.parts[0] not in ALLOWED_TOP):
                fail('unsafe file path: ' + relative)
            destination = project / rel
            ancestor = destination.parent
            while ancestor != project:
                if ancestor.is_symlink():
                    fail('symlinked project directory: ' + str(ancestor))
                ancestor = ancestor.parent
            if destination.is_symlink() or (destination.exists() and not destination.is_file()):
                fail('unexpected file type: ' + relative)
            try:
                replacement = package.read(PREFIX + relative)
            except KeyError:
                fail('missing replacement: ' + relative)
            if sha(replacement) != hashes['new_sha256']:
                fail('replacement hash mismatch: ' + relative)
            if destination.exists():
                existing = sha(destination.read_bytes())
                if existing == hashes['new_sha256']:
                    continue
                if existing not in hashes['old_sha256']:
                    fail('unexpected local modification: ' + relative)
            elif hashes['old_sha256']:
                fail('expected original source missing: ' + relative)
            changes.append((destination, replacement, bool(hashes['executable'])))

        if not changes:
            print('Already upgraded: no changes needed.')
            return
        print('All existing source and replacement hashes verified.')
        print('Staging', len(changes), 'project-only source updates.')
        staged = []
        try:
            # Stage all files before committing any. Preserve unlisted files,
            # including build/, .runtime/, .updates/ and user preferences.
            for destination, content, executable in changes:
                destination.parent.mkdir(parents=True, exist_ok=True)
                fd, tmp = tempfile.mkstemp(prefix='.sd-v014-', dir=destination.parent)
                staged.append((tmp, destination))
                with os.fdopen(fd, 'wb') as f:
                    f.write(content)
                    f.flush()
                    os.fsync(f.fileno())
                os.chmod(tmp, 0o755 if executable else 0o644)
            for tmp, destination in staged:
                os.replace(tmp, destination)
        finally:
            for tmp, _ in staged:
                if os.path.exists(tmp):
                    os.unlink(tmp)
    print('Development source upgraded to v0.0.14:', project)
    print('Preserved build/, .runtime/, .updates/, saved preferences and unrelated files.')


if __name__ == '__main__':
    main()
