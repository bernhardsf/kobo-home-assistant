"""Validate named messages once, then generate the web and native reader labels."""
import json
import re
from pathlib import Path

# Display order only. No translation depends on the order of JSON entries.
LOCALES = ('en', 'de', 'es', 'ja', 'fr', 'it')
STARTUP = ('wifi', 'opening', 'signIn', 'dashboard', 'verify', 'reconnecting')


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate translation key: {key}')
        result[key] = value
    return result


def placeholders(value):
    return sorted(re.findall(r'{\d+}', value))


def load(source):
    data = json.loads(source, object_pairs_hook=unique)
    if set(data) != set(LOCALES):
        raise ValueError('Unexpected or missing reader languages')
    reference = data['en']['messages']
    for code, entry in data.items():
        group = entry['messages']
        if not group or group.keys() != reference.keys():
            raise ValueError(f'{code}: mismatched keys {group.keys() ^ reference.keys()}')
        for key, text in [*group.items(), ('locale.name', entry['name'])]:
            if not re.fullmatch(r'[a-z]+[.][a-z][a-zA-Z0-9]*', key):
                raise ValueError(f'{code}: invalid key {key}')
            if not isinstance(text, str) or not text or text.strip() != text or any(c in text for c in '<>\x60"\r\n'):
                raise ValueError(f'{code}: invalid text for {key}')
            if key in reference and placeholders(text) != placeholders(reference[key]):
                raise ValueError(f'{code}: mismatched placeholders for {key}')
    return ({code: data[code]['name'] for code in LOCALES},
            {code: dict(sorted(data[code]['messages'].items())) for code in LOCALES})


languages, messages = load(Path(__file__).with_name('languages.json').read_text(encoding='utf-8'))


def javascript():
    return 'const koboLanguages=' + json.dumps(languages, ensure_ascii=False) + ';\n' + \
        'const koboMessages=' + json.dumps(messages, ensure_ascii=False) + ';\n'


def native_labels():
    fields = ('code', 'name', *STARTUP)
    lines = ['#pragma once', 'struct ReaderLabels {']
    lines.extend('    const char *' + field + ';' for field in fields)
    lines.extend(['};', 'static constexpr ReaderLabels readerLabels[] = {'])
    for code, name in languages.items():
        values = [code, name, *(messages[code]['startup.' + key] for key in STARTUP)]
        lines.append('    {' + ', '.join(json.dumps(s, ensure_ascii=False) for s in values) + '},')
    return '\n'.join([*lines, '};', ''])
