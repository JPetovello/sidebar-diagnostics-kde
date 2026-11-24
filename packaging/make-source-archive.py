#!/usr/bin/env python3
"""Build the source distribution from explicit, reviewed regular files."""
from pathlib import Path, PurePosixPath
import argparse
import os
import re
import tarfile
import tempfile


def version(root):
    text = (root / 'CMakeLists.txt').read_text(encoding='utf-8')
    match = re.search(r'^project\(SidebarDiagnosticsKDE VERSION (\d+\.\d+\.\d+)\s', text, re.M)
    if not match:
        raise ValueError('Unable to determine the project version')
    return match.group(1)


def source_paths(root):
    manifest = root / 'packaging/source-files.txt'
    if manifest.is_symlink() or manifest.parent.is_symlink():
        raise ValueError('Unsafe source manifest')
    paths = manifest.read_text(encoding='utf-8').splitlines()
    if not paths or len(paths) != len(set(paths)):
        raise ValueError('Empty source manifest or duplicate entries')
    for name in paths:
        path = PurePosixPath(name)
        if not name or path.is_absolute() or '..' in path.parts or str(path) != name or '\\' in name:
            raise ValueError('Invalid source path: ' + name)
        candidate = root
        for part in path.parts:
            candidate = candidate / part
            if candidate.is_symlink():
                raise ValueError('Symlink in source path: ' + name)
        if not candidate.is_file():
            raise ValueError('Missing or non-regular source file: ' + name)
    return sorted(paths)


def build_archive(root, out):
    paths = source_paths(root)
    prefix = 'sidebar-diagnostics-kde-' + version(root)
    archive = out / (prefix + '.tar.gz')
    if archive.is_symlink():
        raise ValueError('Refusing source archive symlink')
    fd, temp = tempfile.mkstemp(dir=out, prefix='.' + prefix + '-', suffix='.tmp')
    os.close(fd)
    try:
        with tarfile.open(temp, 'w:gz', dereference=True) as bundle:
            for name in paths:
                bundle.add(root / name, arcname=prefix + '/' + name, recursive=False)
        with tarfile.open(temp, 'r:gz') as bundle:
            members = bundle.getmembers()
            if [m.name for m in members] != [prefix + '/' + p for p in paths] or not all(m.isfile() for m in members):
                raise ValueError('Archive does not match the regular-file manifest')
        os.chmod(temp, 0o644)
        os.replace(temp, archive)
    finally:
        Path(temp).unlink(missing_ok=True)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', action='store_true')
    parser.add_argument('root', type=Path)
    parser.add_argument('out', nargs='?', type=Path)
    args = parser.parse_args()
    try:
        if args.version:
            print(version(args.root))
        elif args.out is not None:
            print('SOURCE ARCHIVE:', build_archive(args.root, args.out))
        else:
            parser.error('out is required when creating the archive')
    except (OSError, ValueError, tarfile.TarError) as error:
        parser.exit(1, f'STOP: {error}\n')


if __name__ == '__main__':
    main()
