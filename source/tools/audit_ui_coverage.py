"""Audit contextual Notch UI strings and reject untranslated actionable labels."""
from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys
from build_ui_overlays import COMMON_LABELS, PARAMETER_COMPONENTS, SHARED_UI_LABELS
from display_terms import window_terms

sys.dont_write_bytecode = True

SINGLE_OR_TECHNICAL = {
    'A', 'B', 'G', 'H', 'R', 'S', 'V', 'TCB', 'GPU', 'DLSS2', 'WIP', 'WIP_DEV',
    'abViewMode', 'curvesEdits', 'curvesKeys', 'curvesSelects', 'helpers',
    'nodegraphAddAssets', 'nodegraphAndLayer', 'nodegraphExtras', 'onmessage',
    'rangesAndSnapping', 'rightEnd', 'timelineEdits', 'timelineKeys',
    'timelineSelects', 'topbar', 'xlinkTitle', 'height ', 'v', 'b', 'c', 'h', 'w',
}
FIXTURE_TEXT = {
    'Check it out!', 'Check me please', 'Hallothar', 'Im disabled', 'SoloB',
    'I am a placeholder', '3D Primitive n', 'Some action', 'Some status', 'Wow',
    'Menu Item With Missing Icon', 'No icon',
    'He just kept talking in one long incredibly unbroken sentence moving from topic to topic so that no-one had a chance to interrupt; it was really quite hypnotic.',
    'Some really long name for a preset and it will break everything everywhere all at once if not treated correctly',
}
PROPER_LABELS = {
    'Artnet / OSC / TUIO', 'Blacktrax', 'Hokuyo LIDAR', 'HTC Vive / OpenVR',
    'Kinect / Realsense', 'Motive', 'NCAM', 'NDI', 'Oculus Rift', 'OSC', 'Stype',
    'VR', 'ITC Avant Garde Gothic LT Bold', 'Panasonic LightLab BE3D Xinto',
}


def load(path: Path) -> dict:
    return json.loads(path.read_text('utf-8'))


def template_pattern(source: str) -> re.Pattern[str] | None:
    matches = list(re.finditer(r'%([1-9][0-9]?)', source))
    if not matches:
        return None
    parts: list[str] = []
    offset = 0
    captures: dict[str, int] = {}
    group = 0
    for match in matches:
        parts.append(re.escape(source[offset:match.start()]))
        capture = match.group(1)
        if capture in captures:
            parts.append(rf'\{captures[capture]}')
        else:
            group += 1
            captures[capture] = group
            parts.append(r'(.{1,256}?)')
        offset = match.end()
    parts.append(re.escape(source[offset:]))
    return re.compile('^' + ''.join(parts) + '$')


def ignored_reason(value: str, component: str = '') -> str | None:
    if (component, value) in {('exposed-property', 'export'), ('nodes-browser', 'cluster'),
                              ('profiler', 'bar'), ('timecode', 'inspector')}:
        return 'technical-or-internal'
    if (component, value) in {('render-details', 'duration'), ('resource-details', 'thumbnail')}:
        return 'technical-or-internal'
    if component == 'standalone' and value in {'#madewithnotch', 'www.notch.one'}:
        return 'proper-name'
    if component in {'exposed-property', 'property-editor', 'resource-details'} and value in {'X', 'Y', 'Z', 'C', 'D'}:
        return 'coordinate-or-channel'
    if component == 'resource-details' and value in {'.DFX', 'NotchLC'}:
        return 'file-format-or-codec'
    if component == 'property-editor' and value in {'First', 'Second', 'Third', 'One More', 'Option 3', 'Weightmap 2'}:
        return 'upstream-fixture'
    if component == 'render-details':
        if value in {'Something else 1', 'Something else 2'} or value.startswith(('D://Assets/', 'D://Pictures/')):
            return 'upstream-fixture'
        if value in {'1.5x', '2x', '4x', 'GIF', 'JPG', 'PNG', 'RGA', 'sRBG', 'sRBG 2', 'sRBG 3', 'sRGA'} or re.match(r'^\d{3,4} x \d{3,4} ', value):
            return 'resolution-or-format'
    if component == 'launcher':
        # Reviewed against the embedded mock project paths and mock selectors.
        if value in {'90degrees_Armin', 'Boxes', 'cloth_test', 'debug_curve_editor',
                     'expose_link_to_rpop', 'exposed_colour_undo_bug', 'Guides_Renderers (2)',
                     'kansanradio', 'LoopingCloners', 'niko_palikka', 'Pink Sphere',
                     'ResourceInspectorScaleNumeric', 'standalone-test', 'standalone-test-no-exposed',
                     'Cheese', 'Elephant', 'Giraffe', 'Potato', 'SLeep', 'Television', 'Test Property'}:
            return 'upstream-fixture'
        if value in {'Builder PRO', 'Indie', 'RFX', 'VFX'}:
            return 'proper-name'
        if value in {'alpha', 'blue', 'green', 'hue', 'red', 'saturation', 'value', 'left',
                     'placeholder', 'application/x-www-form-urlencoded', 'dfx', 'external_url'}:
            return 'technical-or-internal'
    if value in SINGLE_OR_TECHNICAL:
        return 'technical-or-internal'
    if value in FIXTURE_TEXT or value.startswith('Aborted due to condition callback'):
        return 'upstream-fixture'
    if value in PROPER_LABELS:
        return 'proper-name'
    if re.fullmatch(r'Ctrl\+.+', value):
        return 'shortcut'
    if re.search(r'\.(?:dfxdll|fbx|png|mov|mp3|onnx)$', value, re.IGNORECASE):
        return 'sample-file'
    if re.match(r'^(?:Glass|Plastic|Wood)[0-9a-f]+-', value):
        return 'material-identifier'
    if re.fullmatch(r'(?:\\\\\.\\DISPLAY\d+|\d{3,4}\s*x\s*\d{3,4}(?:\s*//\s*\d+fps)?|\d+x\d+|\d+x\s*\d+:\d+|\d+:\d+x\d+)', value):
        return 'resolution-or-display-id'
    if re.match(r'^(?:ASIO |NVIDIA|Intel\(|Realtek|Speakers|Microphone|Digital Audio Interface|Autodetect - Speakers|B276HK|DELL |MOTU Audio)', value):
        return 'hardware-name'
    if value == 'render-video':
        return 'technical-or-internal'
    if re.match(r'^(?:Composition \d+|3D Property \d+|Default Preset \d+|Factory Preset \d+|User Preset \d+|Untitled Composition .*juju)', value):
        return 'upstream-fixture'
    if value.startswith(('ADDED:', 'ARRAY:', 'CHANGED:', 'DELETED:')):
        return 'upstream-fixture'
    if '\n' in value or '\r' in value or re.search(r'\b(?:transform|bottom|left|top):', value):
        return 'stylesheet'
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--contextual', type=Path, required=True)
    parser.add_argument('--dictionary', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    output = args.output.resolve()
    if output == project or project in output.parents or output.exists():
        raise ValueError('Audit output must be a new path outside the source tree')
    contextual = load(args.contextual.resolve(strict=True))
    dictionary = load(args.dictionary.resolve(strict=True))
    if contextual.get('schema') != 'notch-ui-contextual-strings-v1':
        raise ValueError('Unsupported contextual report schema')
    if dictionary.get('schema') != 'notch-ui-display-v1':
        raise ValueError('Unsupported UI dictionary schema')
    native = load(project / 'translations' / 'dictionary_zh.json')['translations']
    shared = {label: native[label] for label in COMMON_LABELS}
    shared.update(window_terms(project))
    shared.update({label: dictionary['components']['centerbar'][label] for label in SHARED_UI_LABELS})
    parameter_labels = load(project / 'translations' / 'parameters_zh.json')['translations']
    parameter_options = load(project / 'translations' / 'parameter_options_zh.json')['translations']
    actionable: list[dict[str, str]] = []
    ignored: list[dict[str, str]] = []
    covered = 0
    reasons = Counter()
    for component, detail in contextual['components'].items():
        mappings = dictionary['components'].get(component, {})
        templates = [pattern for source in mappings for pattern in [template_pattern(source)] if pattern]
        for source in detail['strings']:
            if (source in mappings or source.strip() in mappings or source in shared or
                    component in PARAMETER_COMPONENTS and (source in parameter_labels or source in parameter_options) or
                    any(pattern.fullmatch(source) for pattern in templates)):
                covered += 1
                continue
            reason = ignored_reason(source, component)
            item = {'component': component, 'source': source}
            if reason:
                item['reason'] = reason
                ignored.append(item)
                reasons[reason] += 1
            else:
                actionable.append(item)
    report = {'schema': 'notch-ui-coverage-audit-v1', 'passed': not actionable,
              'coveredCount': covered, 'ignoredCount': len(ignored),
              'actionableCount': len(actionable), 'ignoredReasons': dict(reasons),
              'actionable': actionable, 'ignored': ignored}
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({key: report[key] for key in
                      ('passed', 'coveredCount', 'ignoredCount', 'actionableCount')}, ensure_ascii=False))
    return 1 if actionable else 0


if __name__ == '__main__':
    raise SystemExit(main())
