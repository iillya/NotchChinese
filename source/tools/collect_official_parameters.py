"""Cache official 2026.2 node labels and help for offline localization review."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from collections import defaultdict
import hashlib
import html
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import urllib.request


PREFIX = 'https://manual.notch.one/2026.2/en/docs/reference/nodes/'


def fetch(url):
    request = urllib.request.Request(url, headers={'User-Agent':'NotchChinese-label-audit/1.0'})
    return urllib.request.urlopen(request, timeout=35).read().decode('utf-8')


def clean(value):
    return ' '.join(html.unescape(re.sub('<[^>]+>', ' ', value)).split())


def is_help_text(text):
    return (bool(re.search(r'[A-Za-z]', text)) and len(text) <= 4096
            and text not in ('TODO', 'TBC') and not text.startswith('T{'))


class NodeMetadata(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.title = ''
        self.description = ''

    def handle_starttag(self, tag, attrs):
        if tag != 'meta':
            return
        values = dict(attrs)
        if values.get('name') == 'description':
            self.description = clean(values.get('content') or '')
        elif values.get('property') == 'og:title':
            self.title = clean(values.get('content') or '')


def descriptions(content):
    """Keep documented help prose separate from labels and enum captions.

    Retain context because identical parameter names can describe different
    operations. Documentation is a candidate corpus, not runtime coverage.
    """
    found = []
    metadata = NodeMetadata()
    metadata.feed(content)
    if metadata.title and is_help_text(metadata.description):
        found.append({'kind': 'node', 'label': metadata.title, 'text': metadata.description})
    for kind in ('attributes', 'inputs', 'outputs'):
        for table in re.findall(r'<table\b[^>]*class="' + kind + r'"[^>]*>(.*?)</table>', content, re.S):
            for row in re.findall(r'<tr\b[^>]*>(.*?)</tr>', table, re.S):
                cells = re.findall(r'<td\b[^>]*>(.*?)</td>', row, re.S)
                if len(cells) < 2:
                    continue
                label = clean(cells[0])
                # Enum explanations remain individual sentences, rather than
                # a flattened parameter+option paragraph that never displays.
                body = re.sub(r'<ul\b[^>]*>.*?</ul>', '', cells[1], flags=re.S)
                text = clean(body)
                if label and is_help_text(text):
                    found.append({'kind': kind, 'label': label, 'text': text})
                for option, detail in re.findall(r'<li>\s*<b>(.*?)</b>(.*?)</li>', cells[1], re.S):
                    text = clean(detail)
                    if is_help_text(text):
                        found.append({'kind': 'option', 'label': label,
                                      'option': clean(option).removesuffix(':').strip(), 'text': text})
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    if output.is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Official source caches must be outside the workspace')
    cache = output / 'html'
    cache.mkdir(parents=True, exist_ok=True)
    sitemap = output / 'sitemap.xml'
    if not sitemap.exists():
        sitemap.write_text(fetch('https://manual.notch.one/sitemap.xml'), encoding='utf-8')
    urls = sorted({html.unescape(url) for url in re.findall(r'<loc>(.*?)</loc>', sitemap.read_text('utf-8'))
                   if url.startswith(PREFIX) and '/wip/' not in url})
    def collect(url):
        path = cache / (hashlib.sha256(url.encode()).hexdigest() + '.html')
        if not path.exists():
            try:
                content = fetch(url)
            except Exception:
                content = fetch(url)
            path.write_text(content, encoding='utf-8')
        content = path.read_text('utf-8')
        labels = set()
        options = set()
        ports = set()
        for table in re.findall(r'<table\b[^>]*class="attributes"[^>]*>(.*?)</table>', content, re.S):
            for value in re.findall(r'<tr>\s*<td\b[^>]*>(.*?)</td>', table, re.S):
                label = clean(value)
                if label and len(label) < 180:
                    labels.add(label)
            for value in re.findall(r'<li>\s*<b>(.*?)</b>', table, re.S):
                option = clean(value).removesuffix(':').strip()
                if option and len(option) < 180:
                    options.add(option)
        for table in re.findall(r'<table\b[^>]*class="(?:inputs|outputs)"[^>]*>(.*?)</table>', content, re.S):
            for value in re.findall(r'<tr>\s*<td\b[^>]*>(.*?)</td>', table, re.S):
                port = clean(value)
                if port and len(port) < 180:
                    ports.add(port)
        metadata = NodeMetadata()
        metadata.feed(content)
        return url, sorted(labels), sorted(options), sorted(ports), descriptions(content), metadata.title
    pages = {}
    failures = {}
    labels = defaultdict(list)
    options = defaultdict(list)
    ports = defaultdict(list)
    help_text = defaultdict(list)
    node_titles = defaultdict(list)
    with ThreadPoolExecutor(max_workers=4) as pool:
        tasks = {pool.submit(collect, url):url for url in urls}
        for index, future in enumerate(as_completed(tasks), 1):
            url = tasks[future]
            try:
                _, found, values, pins, help_items, title = future.result()
                pages[url] = found
                if title:
                    node_titles[title].append(url)
                for label in found:
                    labels[label].append(url)
                for option in values:
                    options[option].append(url)
                for port in pins:
                    ports[port].append(url)
                for item in help_items:
                    context = {key:value for key,value in item.items() if key != 'text'}
                    help_text[item['text']].append({'url':url, **context})
            except Exception as error:
                failures[url] = str(error)
            if index % 25 == 0:
                print(json.dumps({'done':index, 'total':len(urls), 'labels':len(labels), 'failed':len(failures)}), flush=True)
    result = {'schema':'notch-official-parameter-labels-v1', 'pages':dict(sorted(pages.items())),
              'labels':dict(sorted(labels.items())), 'options':dict(sorted(options.items())),
              'ports':dict(sorted(ports.items())), 'help':dict(sorted(help_text.items())),
              'nodeTitles':dict(sorted(node_titles.items())),
              'includesNodeDescriptions':True, 'failures':failures}
    (output / 'parameters.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'pages':len(pages), 'labels':len(labels), 'options':len(options), 'ports':len(ports), 'failures':len(failures)}), flush=True)
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
