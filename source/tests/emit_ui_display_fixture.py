"""Emit the production DOM display script with a deterministic test dictionary."""
from __future__ import annotations

import importlib.util
from pathlib import Path
import sys

sys.dont_write_bytecode = True


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit('Expected output script path')
    output = Path(sys.argv[1]).resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Test output must be outside the source tree')
    module_path = project / 'source' / 'tools' / 'build_ui_overlays.py'
    sys.path.insert(0, str(module_path.parent))
    spec = importlib.util.spec_from_file_location('notch_build_ui_overlays', module_path)
    if spec is None or spec.loader is None:
        raise RuntimeError('Unable to load the production UI overlay builder')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    assert {'nodes-browser', 'floating-search'} <= module.HELP_COMPONENTS
    help_labels = module.help_terms(project)
    assert help_labels['Render the connected nodes as a video source.'] == '将连接的节点渲染为视频源。'
    camera_help = 'Places a camera designed to be controlled directly by a media server when running as a block.'
    assert help_labels[camera_help] == '放置一台摄像机，供模块运行时由媒体服务器直接控制。'
    output.parent.mkdir(parents=True, exist_ok=True)
    parameters = __import__('json').loads((project / 'translations' / 'parameters_zh.json').read_text('utf-8'))['translations']
    mapping = module.component_mapping('property-editor', {'Position X': '测试覆盖'}, parameters)
    assert mapping['Position X'] == '测试覆盖' and mapping['Rotation Heading'] == '航向角旋转'
    assert 'Position X' not in module.component_mapping('menu', {}, parameters)
    options = __import__('json').loads((project / 'translations' / 'parameter_options_zh.json').read_text('utf-8'))['translations']
    merged = module.component_mapping('property-editor', {}, parameters, options)
    assert merged['Back'] == '背面' and merged['Current Playing Camera'] == '当前播放摄像机'
    assert merged['Get World Position X'] == '获取世界位置 X'
    assert merged['Value Nodes'] == '数值节点'
    components = __import__('json').loads((project / 'translations' / 'ui_components_zh.json').read_text('utf-8'))['components']
    assert components['tooltip']['Only calculate collisions on the surface of the object.'] == '仅计算物体表面的碰撞。'
    aliases = __import__('json').loads((project / 'translations' / 'node_aliases_zh.json').read_text('utf-8'))['translations']
    nodes = module.node_mapping(components, aliases, parameters, options)
    for source, target in {
        'Falloff': '衰减', 'Float Array To Points': '浮点数组转点',
        'Gaussian Splats': '高斯泼溅', 'MOVIN Point Cloud': 'MOVIN 点云',
        'Multi-Null Interpolator': '多空对象插值器',
        'Fluid 2D Affector': '二维流体影响器',
        'Field Cache Renderer': '场缓存渲染器',
        'Simple 3D Fields': '简单三维场', 'Video To Fields': '视频生成场',
    }.items():
        assert nodes[source] == target
    assert nodes['3D Primitive: Box'] == '三维图元：盒体'
    assert nodes['Mesh Collision Affector'] == '网格碰撞影响器'
    assert '3D Primitive: My Custom Name' not in nodes
    assert 'Back' not in module.component_mapping('menu', {}, parameters, options)
    native = __import__('json').loads((project / 'translations' / 'dictionary_zh.json').read_text('utf-8'))['translations']
    assert {label: native[label] for label in module.COMMON_LABELS} == {
        'Curves': '曲线', 'New Composition': '新建合成', 'Orbit Camera': '环绕摄像机'}
    output.write_bytes(module.display_script('boundary', {
        'File': '文件',
        '__proto__': '原型标识',
        'Edit': '编辑',
        'Cut': '剪切',
        'View': '视图',
        'New Project': '新建项目',
        'Resource Inspector': '资源检查器',
        'Duplicate Composition: <%1>': '复制合成：<%1>',
        'GPU: %1 ms': 'GPU：%1 毫秒',
        'Found': components['network-edit-dialog']['Found'],
        'connections...': components['network-edit-dialog']['connections...'],
        'Select': components['node-settings']['Select'],
        'Position X': parameters['Position X'],
        'Rotation Heading': parameters['Rotation Heading'],
        'Render the connected nodes as a video source.': help_labels['Render the connected nodes as a video source.'],
        camera_help: help_labels[camera_help],
        'Diameter': parameters['Diameter'],
        'Centre (Zero)': parameters['Centre (Zero)'],
        'Alpha Blend': options['Alpha Blend'],
        'Only calculate collisions on the surface of the object.': components['tooltip']['Only calculate collisions on the surface of the object.'],
    }))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
