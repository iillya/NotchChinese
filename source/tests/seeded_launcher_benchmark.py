"""Reuse only task-owned content downloads for comparable Launcher measurements."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys

import run_probe


def main():
    seed = Path(sys.argv.pop(1)).resolve(strict=True)
    task_root = (Path(os.environ['TEMP']) / 'NotchChinese-work').resolve(strict=True)
    if not seed.is_relative_to(task_root):
        raise ValueError('Content seed must belong to the external task workspace')
    if '--edition' not in sys.argv or sys.argv[sys.argv.index('--edition') + 1] != 'launcher':
        raise ValueError('Content benchmark is restricted to Launcher')
    original = run_probe.isolated_environment

    def environment(base, directory):
        result = original(base, directory)
        records = []
        destination = Path(result['LOCALAPPDATA']) / 'Notch'
        for name in ('ContentCache', 'Downloads'):
            source = seed / name
            if not source.is_dir():
                raise ValueError('Missing task content seed: ' + name)
            for path in [source, *source.rglob('*')]:
                if path.is_symlink() or getattr(path.stat(), 'st_file_attributes', 0) & 0x400:
                    raise ValueError('Linked content seed is not allowed')
                if path.is_file():
                    records.append({'file': path.relative_to(seed).as_posix(),
                                    'sha256': hashlib.sha256(path.read_bytes()).hexdigest()})
            shutil.copytree(source, destination / name)
        (directory / 'content-seed.json').write_text(json.dumps(records, indent=2), 'utf-8')
        return result

    run_probe.isolated_environment = environment
    try:
        return run_probe.main()
    finally:
        run_probe.isolated_environment = original


if __name__ == '__main__':
    raise SystemExit(main())
