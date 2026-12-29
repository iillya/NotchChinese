"""Verify stale generation reports cannot overwrite reviewed translations."""
import json
from pathlib import Path
import subprocess
import sys


def main():
    root = Path(sys.argv[1]).resolve()
    project = Path(__file__).resolve().parents[2]
    if root.is_relative_to(project) or root.exists():
        raise ValueError('Expected a new external test directory')
    root.mkdir(parents=True)
    dictionary = root / 'dictionary.json'
    report = root / 'generated.json'
    dictionary.write_text(json.dumps({'schema':'notch-parameter-display-v1', 'translations':{
        'Position':'位置', 'Apply To Position':'旧生成译文',
        'Apply To Scale':'仅应用于缩放（人工校订）'}}, ensure_ascii=False), 'utf-8')
    report.write_text(json.dumps({'additions':{
        'Apply To Position':'旧生成译文', 'Apply To Scale':'应用缩放旧译文'}}, ensure_ascii=False), 'utf-8')
    tool = project / 'source/tools/refine_parameter_translations.py'
    for index in range(2):
        output = root / f'result-{index}.json'
        subprocess.run([sys.executable,'-B',str(tool),'--dictionary',str(dictionary),
                        '--generated-report',str(report),'--report',str(output)], check=True)
        values = json.loads(dictionary.read_text('utf-8'))['translations']
        assert values['Apply To Position'] == '应用于位置'
        assert values['Apply To Scale'] == '仅应用于缩放（人工校订）'
        changes = json.loads(output.read_text('utf-8'))
        assert changes['count'] == (1 if index == 0 else 0)
        assert 'Apply To Scale' in changes['preserved']
    print('PASS: stale generation report preservation and idempotent refinement')


if __name__ == '__main__':
    main()
