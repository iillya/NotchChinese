"""Fail when generated artifacts or caches leak into the Notch source tree."""
from __future__ import annotations

import json
import os
import re
from pathlib import Path
import sys

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parents[2]
GENERATED_SUFFIXES = {
    '.obj', '.lib', '.exp', '.dll', '.exe', '.pdb', '.ilk', '.idb', '.pch',
    '.pyc', '.tmp', '.dmp', '.log', '.jsonl', '.uipak', '.zip', '.7z', '.bak',
}
GENERATED_DIRECTORIES = {'__pycache__', '.pytest_cache', '.mypy_cache', '.ruff_cache', 'build'}


def inspect_workspace(root: Path = ROOT) -> list[str]:
    root = root.resolve(strict=True)
    version = re.search(r'NOTCH_CHINESE_VERSION\s+L"([^"]+)"',
                        (root / 'source/version.h').read_text('utf-8')).group(1)
    findings: list[str] = []
    for current, folders, files in os.walk(root, followlinks=False):
        directory = Path(current)
        folders[:] = [name for name in folders if name != '.git']
        for name in list(folders):
            path = directory / name
            attributes = getattr(path.stat(), 'st_file_attributes', 0)
            if path.is_symlink() or attributes & 0x400:
                findings.append(path.relative_to(root).as_posix() + ': linked directory')
                folders.remove(name)
            elif name in GENERATED_DIRECTORIES:
                findings.append(path.relative_to(root).as_posix() + ': generated directory')
                folders.remove(name)
        for name in files:
            path = directory / name
            if path.relative_to(root).as_posix() == f'dist/NotchChineseInstaller-{version}.exe' and not path.is_symlink():
                continue  # The sole user-requested final delivery artifact.
            if path.suffix.casefold() in GENERATED_SUFFIXES:
                findings.append(path.relative_to(root).as_posix() + ': generated file')
    return sorted(findings)


def main() -> int:
    findings = inspect_workspace()
    print(json.dumps({'clean': not findings, 'findings': findings}, ensure_ascii=False))
    return 1 if findings else 0


if __name__ == '__main__':
    raise SystemExit(main())
