"""Six languages for the battery dialog and native toolbar."""
import json
import re
from pathlib import Path

root = Path(__file__).resolve().parent
data = json.loads((root / 'languages.json').read_text())
languages = data['languages']
rows = data['messages']
assert list(languages) == ['en', 'de', 'es', 'ja', 'fr', 'it']
assert len({row[0] for row in rows}) == len(rows)
for row in rows:
    assert len(row) == len(languages), row
    for text in row:
        assert text and text.strip() == text and not any(c in text for c in '<>`\n'), row
        assert sorted(re.findall(r'{\d+}', text)) == sorted(re.findall(r'{\d+}', row[0])), row

def javascript():
    return 'const koboLanguages=' + json.dumps(languages, ensure_ascii=False) + ';\n' + \
        'const koboMessages=' + json.dumps(rows, ensure_ascii=False) + ';\n'
