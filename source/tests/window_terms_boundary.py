"""Exercise real dialog binary layouts and shared window/channel dictionaries."""
import hashlib
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from extract_window_resources import dialog
from display_terms import window_terms, channel_terms, help_terms, placeholders
from build_ui_overlays import component_mapping, menu_mapping


def wide(value):
    return value.encode('utf-16le') + b'\0\0'


def main():
    project = Path(__file__).resolve().parents[2]
    output = Path(sys.argv[1]).resolve()
    if output.is_relative_to(project):
        raise ValueError('Test fixtures must be external')
    output.mkdir(parents=True, exist_ok=True)
    standard = struct.pack('<IIHhhhh', 0, 0, 1, 1, 2, 300, 120) + b'\0\0' * 2 + wide('Preferences')
    standard += b'\0' * (-len(standard) % 4)
    standard += struct.pack('<IIhhhhH', 0, 0, 5, 6, 70, 12, 101) + b'\xff\xff\x82\x00' + wide('Width:') + b'\0\0'
    digest = hashlib.sha256(standard).digest()
    parsed = dialog(standard)
    assert parsed['title'] == 'Preferences' and parsed['rect'] == [1, 2, 300, 120]
    assert parsed['controls'][0]['text'] == 'Width:' and parsed['controls'][0]['id'] == 101
    assert parsed['controls'][0]['class'] == {'ordinal': 0x82}
    assert hashlib.sha256(standard).digest() == digest
    extended = struct.pack('<HHIIIHhhhh', 1, 0xffff, 0, 0, 0x40, 1, 0, 0, 240, 180)
    extended += b'\0\0' * 2 + wide('Settings') + struct.pack('<HHBB', 9, 400, 0, 1) + wide('Segoe UI')
    extended += b'\0' * (-len(extended) % 4)
    extended += struct.pack('<IIIhhhhI', 19, 0, 0, 4, 8, 60, 15, 100001) + wide('BUTTON') + wide('恢复默认') + b'\0\0'
    parsed = dialog(extended)
    assert parsed['font']['face'] == 'Segoe UI' and parsed['font']['points'] == 9
    assert parsed['controls'][0]['id'] == 100001 and parsed['controls'][0]['text'] == '恢复默认'
    for data in (b'', standard[:-1], extended[:-3]):
        try:
            dialog(data)
        except (ValueError, struct.error, UnicodeError):
            pass
        else:
            raise AssertionError('Truncated dialog accepted')
    labels = window_terms(project)
    help_terms(project)
    assert placeholders('Progress 100%%: %1 / %02d / %s') == ['%02d', '%1', '%s']
    assert placeholders('about 30% erroneous codewords and 7% errors') == []
    assert labels['Preferences'] == '首选项'
    assert labels['Override DPI'] == '自定义 DPI'
    assert labels['The following resources could not be loaded:'] == '以下资源无法加载：'
    required_preferences = {'Cut Composition': '剪切合成',
     'Copy Composition': '复制合成',
     'Copy Node Material Properties': '复制节点材质属性',
     'Undo Create Compositions': '撤销创建合成',
     'Redo Create Compositions': '重做创建合成',
     'Reset Splitter Position': '重置分隔栏位置',
     'Show Tooltips': '显示工具提示',
     'Material Nodes': '材质节点',
     'Show Material Thumbnails': '显示材质缩略图',
     'Enable Rendering': '启用渲染',
     'Enable GPU Hang Detection': '启用 GPU 无响应检测',
     'Viewport': '视口',
     'Enable Viewport Axis Labels': '显示视口坐标轴标签',
     'Links': '连线',
     'Parent Linking Behaviour': '父级连接方式',
     'Reparent': '重新指定父级',
     'Multi-Parent': '多个父级',
     'Node Colours': '节点颜色',
     'Default': '默认',
     'Saturated': '高饱和度',
     'Desaturated': '低饱和度',
     'Show Hints': '显示操作提示',
     'Show Node List Tooltips': '显示节点列表工具提示',
     'Time Segments': '时间片段',
     'Time Segments Disabled By Default': '默认禁用时间片段',
     'Asset Library Paths': '资源库路径',
     'Library 1 Path': '资源库 1 路径',
     'Library 2 Path': '资源库 2 路径',
     'Library 3 Path': '资源库 3 路径',
     'Enable Expanded View': '启用展开视图',
     'Privacy': '隐私',
     'Send anonymous software diagnostic data to Notch to help improve the project': '向 Notch '
                                                                                     '发送匿名软件诊断数据，帮助改进软件',
     'Send anonymous software diagnostic data to Notch to help improve the project.': '向 Notch '
                                                                                      '发送匿名软件诊断数据，帮助改进软件。'}
    for source, target in required_preferences.items():
        assert labels[source] == target
    parameters = json.loads((project / 'translations/parameters_zh.json').read_text('utf-8'))['translations']
    options = json.loads((project / 'translations/parameter_options_zh.json').read_text('utf-8'))['translations']
    components = json.loads((project / 'translations/ui_components_zh.json').read_text('utf-8'))['components']
    popup = menu_mapping(components, parameters, options, labels)
    for source in ('Perspective View', 'Left View', 'Front View', 'Top View', 'Orbit View', 'Current Playing Camera'):
        assert popup[source] == parameters[source]
    assert 'Back' not in popup
    popup.update({'Add': '添加'})
    assert popup['Add'] == '添加'
    assert 'Perspective View' not in component_mapping('launcher', {}, parameters, options)
    channels = channel_terms(parameters)
    for base in ('Specular Colour', 'Rim Lighting Colour', 'Absorption Colour', 'Shadow Catcher Colour', 'Diffuse Coat'):
        for channel in 'RGBA':
            assert channels[base + ' ' + channel] == parameters[base] + ' ' + channel
    assert channel_terms({'My Custom Node': '自定义节点', 'Color Map': '颜色贴图'}) == {}
    assert channel_terms({'Test Colour': '测试颜色', 'Test Colour R': '手工红色'})['Test Colour R'] == '手工红色'
    fixture = output / 'invalid/translations'
    fixture.mkdir(parents=True, exist_ok=True)
    (fixture / 'window_labels_zh.json').write_text(json.dumps({'schema':'notch-window-display-v1', 'translations':{'Page %i of %i':'第 %i 页'}}), 'utf-8')
    try:
        window_terms(fixture.parent)
    except ValueError:
        pass
    else:
        raise AssertionError('Lost placeholder accepted')
    (fixture / 'help_zh.json').write_text(json.dumps({'schema':'notch-help-display-v1', 'translations':{'Value %1 from %s':'来自 %s 的值'}}), 'utf-8')
    try:
        help_terms(fixture.parent)
    except ValueError:
        pass
    else:
        raise AssertionError('Lost help placeholder accepted')
    print('PASS: standard/extended window resources, malformed rejection, window labels, exact RGBA variants, custom-name preservation and placeholders')


if __name__ == '__main__':
    main()
