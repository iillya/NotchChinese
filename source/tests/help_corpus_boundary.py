"""Keep help prose, option explanations and port context independently auditable."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from collect_official_parameters import descriptions


def main():
    content = '''<table class="attributes"><tr><th>Parameter</th><th>Details</th></tr>
      <tr><td>Mode</td><td>Choose &amp; compare.<ul><li><b>Surface :</b>
      Only calculate collisions on the surface of the object.</li></ul></td></tr>
      <tr><td>Advanced</td><td>TODO</td></tr></table>
      <table class="inputs"><tr><td>Object</td><td>The <em>input</em> object.</td></tr></table>
      <table class="outputs"><tr><td>Object</td><td>The output object.</td></tr></table>'''
    assert descriptions(content) == [
        {'kind':'attributes', 'label':'Mode', 'text':'Choose & compare.'},
        {'kind':'option', 'label':'Mode', 'option':'Surface',
         'text':'Only calculate collisions on the surface of the object.'},
        {'kind':'inputs', 'label':'Object', 'text':'The input object.'},
        {'kind':'outputs', 'label':'Object', 'text':'The output object.'}]
    assert descriptions('<table class="attributes"><tr><td>Empty</td></tr></table>') == []
    metadata = """<meta content='Camera &amp; Tracking' property='og:title'>
      <meta content="Places a camera designed to be controlled directly by a media server when running as a block."
            name="description">"""
    assert descriptions(metadata) == [{'kind': 'node', 'label': 'Camera & Tracking',
        'text': 'Places a camera designed to be controlled directly by a media server when running as a block.'}]
    assert descriptions('<meta name="description" content=""><meta property="og:title" content="Node">') == []
    assert descriptions('''<table class="attributes">
      <tr><td>Empty</td><td>.</td></tr>
      <tr><td>Unresolved</td><td>T{att-node-parent-transform-world-position-only</td></tr>
      </table>''') == []

    print('PASS: help corpus separation, entities, enum and port contexts')


if __name__ == '__main__':
    main()
