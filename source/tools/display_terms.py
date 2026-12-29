"""Shared reviewed window labels and finite parameter-channel display captions."""
from pathlib import Path
import re
from merge_ui_suggestions import load


def placeholders(value: str) -> list[str]:
    # Literal %% is not a formatting argument.
    pattern = r'%%|(?<![0-9])%(?:(?:[0-9]+\$)?[-+ #0]*[0-9]*(?:\.[0-9]+)?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcspn]|[1-9][0-9]?)'
    return sorted(token for token in re.findall(pattern, value) if token != '%%')


def window_terms(project: Path) -> dict[str, str]:
    document = load(project / 'translations' / 'window_labels_zh.json')
    if document.get('schema') != 'notch-window-display-v1':
        raise ValueError('Unsupported window display dictionary')
    entries = document['translations']
    for source, target in entries.items():
        if not isinstance(source, str) or not isinstance(target, str) or not source or not target or max(len(source), len(target)) > 4096:
            raise ValueError('Invalid window display entry')
        if placeholders(source) != placeholders(target):
            raise ValueError(f'Window placeholder mismatch: {source}')
    return entries


def channel_terms(parameters: dict[str, str]) -> dict[str, str]:
    """Expand only reviewed colour-valued names, never arbitrary runtime text.

    The host exposes separate scalar ports by appending R/G/B/A to a colour
    property. Generate exact entries once in the build, retaining channel IDs.
    Existing reviewed full captions always override these derived entries.
    """
    result = {}
    for source, target in parameters.items():
        if not re.search(r'\b(?:Colou?r|Coat|Tint|Albedo)$', source, re.IGNORECASE):
            continue
        if not re.search(r'[\u3400-\u9fff]', target):
            continue
        spellings = {source, re.sub(r'\bColour\b', 'Color', source), re.sub(r'\bColor\b', 'Colour', source)}
        for name in sorted(spellings):
            for channel in 'RGBA':
                caption = name + ' ' + channel
                result[caption] = parameters.get(caption, target + ' ' + channel)
    return result


def help_terms(project: Path) -> dict[str, str]:
    document = load(project / 'translations' / 'help_zh.json')
    if document.get('schema') != 'notch-help-display-v1':
        raise ValueError('Unsupported help display dictionary')
    entries = document['translations']
    for source, target in entries.items():
        if not isinstance(source, str) or not isinstance(target, str) or not source or not target or max(len(source), len(target)) > 8192:
            raise ValueError('Invalid help display entry')
        if placeholders(source) != placeholders(target):
            raise ValueError(f'Help placeholder mismatch: {source}')
    return entries
