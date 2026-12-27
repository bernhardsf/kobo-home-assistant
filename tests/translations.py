"""Keep message identities stable when translators reorder or edit catalogs."""
import json
from pathlib import Path
import re
import sys
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
import catalog


class TranslationTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads((root / 'languages.json').read_text())

    def test_order_independent(self):
        for entry in self.data.values():
            entry['messages'] = dict(reversed(entry['messages'].items()))
        self.assertEqual(catalog.load(json.dumps(dict(reversed(self.data.items())))),
                         (catalog.languages, catalog.messages))

    def test_keys_used(self):
        source = (root / 'client/tools.js').read_text()
        used = set(re.findall(r"""['"]((?:battery|common|light|power|settings|sleep|startup|timer)\.[A-Za-z0-9]+)['"]""", source))
        used.update('startup.' + key for key in catalog.STARTUP)
        used.update(('tabs.floorPlan', 'tabs.scenes'))
        self.assertEqual(used, set(catalog.messages['en']))

    def test_invalid_catalog(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            catalog.load('{"en": {}, "en": {}}')
        de = self.data['de']['messages']
        de['battery.remaining'] = '{0}%'
        with self.assertRaisesRegex(ValueError, 'placeholders'):
            catalog.load(json.dumps(self.data))
        del de['settings.done']
        with self.assertRaisesRegex(ValueError, 'mismatched keys'):
            catalog.load(json.dumps(self.data))


if __name__ == '__main__':
    unittest.main()
