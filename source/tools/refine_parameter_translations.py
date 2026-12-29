"""Refine generated parameter phrases without replacing hand-reviewed terms."""
import argparse
from pathlib import Path
import re
import sys
sys.dont_write_bytecode = True
from compose_parameter_translations import TERMS, WORDS
from merge_ui_suggestions import atomic_json, load


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--generated-report', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--dictionary', type=Path,
                        help='Explicit dictionary file; defaults to the maintained parameter dictionary')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.report.resolve().is_relative_to(project):
        raise ValueError('Report must be external')
    path = args.dictionary or project / 'translations' / 'parameters_zh.json'
    document = load(path)
    entries = document['translations']
    terms = dict(TERMS)
    terms.update(WORDS)
    terms.update(entries)
    patterns = [(re.compile(r'(?<![A-Za-z0-9])'+re.escape(key)+r'(?![A-Za-z0-9])'), value)
                for key,value in sorted(terms.items(), key=lambda item:-len(item[0]))]
    def noun(source):
        if source in entries:
            return entries[source]
        for pattern,value in patterns:
            source = pattern.sub(lambda _:value, source)
        return re.sub(r'(?<=[\u3400-\u9fff])\s+(?=[\u3400-\u9fff])','',source)
    overrides = {
        'Apply Node Transform To Array Elements Only':'仅将节点变换应用于数组元素',
        'Apply PostFX Before Alpha Image Input (Legacy)':'在透明度图像输入前应用后期特效（旧版）',
        'Apply Transforms On GPU (Low-latency, only suitable for parenting geometry)':'在 GPU 上应用变换（低延迟，仅适用于几何体父子关联）',
        'Apply To Non-Alphanumerics':'应用于非字母数字字符',
        'Apply To Per-Index UVs':'应用于逐索引 UV',
        'Apply To Per-Vertex UVs':'应用于逐顶点 UV',
        'Num Beats Offset':'节拍数量偏移', 'Num Particles Used':'已使用粒子数量',
        'Num Tiles Mode':'图块数量模式', 'Volume':'体积',
    }
    changes = {}
    preserved = []
    for source, generated in load(args.generated_report)['additions'].items():
        old = entries.get(source)
        if old is None or old != generated:
            preserved.append(source)
            continue
        value = old
        match = re.fullmatch(r'Apply (.+) (After|Before) (.+)', source)
        if match:
            value = '在'+noun(match[3])+('后' if match[2]=='After' else '前')+'应用'+noun(match[1])
        match = re.fullmatch(r'Apply To (.+?)( Only)?', source)
        if match:
            value = ('仅' if match[2] else '')+'应用于'+noun(match[1])
        match = re.fullmatch(r'(.+) Enabled', source)
        if match:
            value = '启用'+noun(match[1])
        match = re.fullmatch(r'(.+) Only', source)
        if match and not source.startswith('Apply '):
            value = '仅'+noun(match[1])
        match = re.fullmatch(r'Num (.+)', source)
        if match:
            body = match[1]
            axis = re.search(r' ([XYZ])$', body)
            if axis:
                body = body[:-2]
            value = noun(body)
            if not value.endswith(('数','数量','次数')):
                value += '数量'
            if axis:
                value = axis[1]+' 方向'+value
        value = overrides.get(source, value)
        value = value.replace('次数数量','次数').replace('通道数数量','通道数').replace('段数数量','段数').replace('层数数量','层数')
        if value != old:
            changes[source] = {'before':old, 'after':value}
            entries[source] = value
    atomic_json(path, document)
    atomic_json(args.report, {'changes':changes, 'count':len(changes), 'preserved':preserved})
    print('Refined parameter phrases:', len(changes))


if __name__ == '__main__':
    main()
