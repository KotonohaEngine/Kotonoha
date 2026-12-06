import json
from pathlib import Path
import tempfile
import unittest
from luca_menu_catalog import convert


class MenuCatalogTest(unittest.TestCase):
    def test_catalog_conflict(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "menu.json"
            path.write_text(json.dumps({"entries": [
                {"en": "Close", "fr": "Fermer"},
                {"en": "Save", "fr": "Enregistrer"},
                {"en": "Save", "fr": "Sauver"},
            ]}), encoding="utf-8")
            labels, conflicts = convert(path, "fr")
            self.assertEqual(labels, {"Close": "Fermer"})
            self.assertEqual(conflicts, {"Save": ["Enregistrer", "Sauver"]})

    def test_literal_patch_does_not_execute(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "patches.py"
            path.write_text(
                "raise RuntimeError('must not execute')\n"
                "PATCHES = [(0, b'Close', 'Fermer', 'utf-8'), "
                "(4, 'Load', 'Charger', 'context', 'budget 4', 'utf-8')]\n",
                encoding="utf-8")
            labels, conflicts = convert(path, "fr")
            self.assertEqual(labels, {"Close": "Fermer", "Load": "Charger"})
            self.assertEqual(conflicts, {})


if __name__ == "__main__":
    unittest.main()
