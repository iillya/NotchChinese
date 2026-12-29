"""Build pure-display UiPak overlays from unpacked Notch UI resources."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from display_terms import window_terms, channel_terms, help_terms


NAME_BYTES = 2048
PARAMETER_COMPONENTS = frozenset({'property-editor', 'node-settings', 'exposed-property', 'tooltip', 'infobox'})
COMMON_LABELS = frozenset({'Curves', 'New Composition', 'Orbit Camera'})
SHARED_UI_LABELS = frozenset({'- None -', 'Add New Layer', 'Composition', 'Global', 'Groups',
                              'Nodes', 'Properties', 'See Manual'})
HELP_COMPONENTS = frozenset({'tooltip', 'infobox', 'property-editor', 'node-settings', 'exposed-property',
                             'nodes-browser', 'floating-search'})


def node_mapping(components: dict, aliases: dict[str, str], parameters: dict[str, str],
                 options: dict[str, str]) -> dict[str, str]:
    pool: dict[str, set[str]] = {}
    for name in ('nodes-browser', 'floating-search'):
        for source, target in components.get(name, {}).items():
            pool.setdefault(source, set()).add(target)
    result = {source: next(iter(values)) for source, values in pool.items() if len(values) == 1}
    result.update(aliases)
    values = dict(options)
    values.update(parameters)
    # Default graph captions combine the node type with its shape. Derive
    # these from maintained terms; arbitrary custom names remain untouched.
    for prefix, shapes in {'3D Primitive': ('Sphere','Box','Cylinder','Torus','Icosphere','Plane','Cone','Arrow'),
                           '2D Primitive': ('Circle','Rectangle','Triangle')}.items():
        if prefix in result:
            for shape in shapes:
                if shape in values:
                    result[prefix + ': ' + shape] = result[prefix] + '：' + values[shape]
    return result


def menu_mapping(components: dict, parameters: dict[str, str], options: dict[str, str],
                 common: dict[str, str]) -> dict[str, str]:
    # Popup menus receive host-provided parameter/enum captions. Exclude terms
    # with conflicting meanings across maintained UI contexts, such as Back.
    meanings: dict[str, set[str]] = {}
    for mapping in [parameters, options, common, *components.values()]:
        for source, target in mapping.items():
            meanings.setdefault(source, set()).add(target)
    candidates = dict(options)
    candidates.update(parameters)
    return {source: target for source, target in candidates.items() if len(meanings[source]) == 1}


def component_mapping(component: str, local: dict[str, str], parameters: dict[str, str],
                      options: dict[str, str] | None = None) -> dict[str, str]:
    result = dict(options or {}) if component in PARAMETER_COMPONENTS else {}
    if component in PARAMETER_COMPONENTS:
        result.update(parameters)
    result.update(local)
    for source, target in result.items():
        if not isinstance(source, str) or not isinstance(target, str) or not source or not target or max(len(source), len(target)) > 4096:
            raise ValueError(f'Invalid display translation in {component}')
    return result


def unique_object(pairs: list[tuple[str, object]]) -> dict[str, object]:
    result: dict[str, object] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate JSON key: {key}')
        result[key] = value
    return result


def sha256(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def display_script(component: str, translations: dict[str, str]) -> bytes:
    mapping = json.dumps(json.dumps(translations, ensure_ascii=False, separators=(',', ':')), ensure_ascii=False)
    component_json = json.dumps(component, ensure_ascii=False)
    # Text nodes and presentation-only attributes are rewritten after React
    # renders. Source objects and input values are never touched. Keeping the
    # matcher in a standalone source file also lets the Node regression test
    # exercise the exact script shipped inside every UiPak.
    template_path = Path(__file__).with_name('notch_chinese_display.js')
    template = template_path.read_text('utf-8')
    if template.count('__NOTCH_COMPONENT__') != 1 or template.count('__NOTCH_DICTIONARY__') != 1:
        raise ValueError('Display script template markers are invalid')
    script = template.replace('__NOTCH_COMPONENT__', component_json).replace('__NOTCH_DICTIONARY__', mapping)
    return script.encode('utf-8')


def pack(files: list[tuple[str, bytes]]) -> bytes:
    if not files or len(files) > 10000:
        raise ValueError('Invalid UiPak file count')
    records = bytearray()
    payload = bytearray()
    names: set[str] = set()
    for name, value in files:
        normalized = name.replace('/', '\\')
        encoded = normalized.encode('utf-8')
        if not encoded or len(encoded) >= NAME_BYTES or normalized.startswith(('\\', '/')) or '..' in Path(name).parts:
            raise ValueError(f'Unsafe UiPak path: {name}')
        folded = normalized.casefold()
        if folded in names:
            raise ValueError(f'Duplicate UiPak path: {name}')
        names.add(folded)
        offset = len(payload)
        records += encoded + b'\0' * (NAME_BYTES - len(encoded))
        records += struct.pack('<QQ', offset, len(value))
        payload += value
    return struct.pack('<II', 1, len(files)) + records + payload


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--unpacked', type=Path, required=True)
    parser.add_argument('--dictionary', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    unpacked = args.unpacked.resolve(strict=True)
    dictionary_path = args.dictionary.resolve(strict=True)
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Overlay output must be outside the source tree')
    if output.exists() and any(output.iterdir()):
        raise FileExistsError(f'Refusing non-empty output directory: {output}')
    output.mkdir(parents=True, exist_ok=True)
    document = json.loads(dictionary_path.read_text('utf-8'), object_pairs_hook=unique_object)
    if document.get('schema') != 'notch-ui-display-v1' or set(document) != {'schema', 'components'}:
        raise ValueError('Unsupported UI dictionary schema')
    components = document['components']
    if not isinstance(components, dict) or not components:
        raise ValueError('UI component dictionary is empty')
    native = json.loads((project / 'translations' / 'dictionary_zh.json').read_text('utf-8'), object_pairs_hook=unique_object)['translations']
    common = {label: native[label] for label in COMMON_LABELS}
    common.update(window_terms(project))
    common.update({label: components['centerbar'][label] for label in SHARED_UI_LABELS})
    manifest: list[dict[str, object]] = []
    aliases = json.loads((project / 'translations' / 'node_aliases_zh.json').read_text('utf-8'), object_pairs_hook=unique_object)['translations']
    parameter_document = json.loads((project / 'translations' / 'parameters_zh.json').read_text('utf-8'), object_pairs_hook=unique_object)
    if parameter_document.get('schema') != 'notch-parameter-display-v1':
        raise ValueError('Unsupported parameter display dictionary')
    option_document = json.loads((project / 'translations' / 'parameter_options_zh.json').read_text('utf-8'), object_pairs_hook=unique_object)
    if option_document.get('schema') != 'notch-parameter-options-v1':
        raise ValueError('Unsupported parameter option dictionary')
    shared_nodes = node_mapping(components, aliases, parameter_document['translations'], option_document['translations'])
    shared_channels = channel_terms(parameter_document['translations'])
    for component, translations in sorted(components.items()):
        # Components without literal labels still need the display script for
        # dynamic content, font layout and cross-document language switching.
        if not re.fullmatch(r'[a-z0-9-]+', component) or not isinstance(translations, dict):
            raise ValueError(f'Invalid component mapping: {component}')
        # Host-provided navigation labels can occur in multiple documents even
        # when their literals are absent from a component's bundled JavaScript.
        clean: dict[str, str] = dict(common)
        if component == 'menu':
            clean.update(menu_mapping(components, parameter_document['translations'],
                                      option_document['translations'], common))
        if component in PARAMETER_COMPONENTS:
            # Parameter/enum meanings beat generic window actions, e.g. the
            # Erase blend mode remains 擦除 rather than the editor action 清除.
            clean.update(option_document['translations'])
            clean.update(parameter_document['translations'])
        if component in HELP_COMPONENTS:
            # One maintained help corpus serves floating tooltips and inline
            # descriptions. Per-component reviewed overrides still win below.
            clean.update(help_terms(project))
            clean.update(components.get('tooltip', {}))
        if component in ('nodes-browser', 'floating-search', 'menu') or component in PARAMETER_COMPONENTS:
            clean.update(shared_nodes)
            clean.update(shared_channels)
        for source, translated in translations.items():
            if not isinstance(source, str) or not isinstance(translated, str) or not source or not translated:
                raise ValueError(f'Invalid translation in {component}')
            if len(source) > 4096 or len(translated) > 4096:
                raise ValueError(f'Oversized translation in {component}')
            clean[source] = translated
        clean = component_mapping(component, clean, parameter_document['translations'], option_document['translations'])
        component_root = (unpacked / component).resolve(strict=True)
        if component_root.parent != unpacked:
            raise ValueError(f'Component path escaped unpacked root: {component}')
        files: list[tuple[str, bytes]] = []
        for path in sorted(component_root.rglob('*')):
            if not path.is_file() or path.is_symlink():
                continue
            relative = path.relative_to(component_root).as_posix()
            if relative == 'notch-chinese-display.js':
                raise ValueError(f'Unexpected existing overlay script in {component}')
            value = path.read_bytes()
            if relative == 'index.html':
                html = value.decode('utf-8', 'strict')
                marker = '</head>'
                position = html.lower().find(marker)
                if position < 0:
                    raise ValueError(f'index.html has no head terminator in {component}')
                html = html[:position] + '<script src="./notch-chinese-display.js"></script>' + html[position:]
                value = html.encode('utf-8')
            # Original scripts, images and fonts stay in the host's embedded
            # archive. Only the display entry point is replaced in memory.
            if relative == 'index.html':
                files.append((relative, value))
        script = display_script(component, clean)
        files.append(('notch-chinese-display.js', script))
        archive = struct.pack('<I', 2) + pack(files)[4:]
        destination = output / f'{component}.uipak'
        destination.write_bytes(archive)
        manifest.append({'component': component, 'file': destination.name,
                         'translationCount': len(clean), 'fileCount': len(files),
                         'size': len(archive), 'sha256': sha256(archive),
                         'scriptSha256': sha256(script)})
    result = {'schema': 'notch-ui-overlay-v1', 'dictionarySha256': sha256(dictionary_path.read_bytes()),
              'packageCount': len(manifest), 'storage': 'display-delta-v2', 'packages': manifest}
    (output / 'overlay-manifest.json').write_text(
        json.dumps(result, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({'packageCount': len(manifest),
                      'translationCount': sum(int(item['translationCount']) for item in manifest),
                      'output': str(output)}, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

