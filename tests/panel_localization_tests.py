"""Check desktop panel message catalogs and their call sites."""

import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "src/core/localization"
DESKTOP = ROOT / "apps/desktop"
ENTRY = re.compile(r'^\s*\{("(?:[^"\\]|\\.)*"),\s*("(?:[^"\\]|\\.)*")\},\s*$', re.MULTILINE)
PLACEHOLDER = re.compile(r"\{([A-Za-z_][A-Za-z_0-9]*)\}")


def read_catalog(name):
    source = (CATALOG / name).read_text(encoding="utf-8")
    entries = [(json.loads(key), json.loads(value)) for key, value in ENTRY.findall(source)]
    if len(entries) != len(source.splitlines()):
        raise AssertionError("Invalid catalog entry")
    if len(dict(entries)) != len(entries):
        raise AssertionError("Duplicate catalog key")
    return dict(entries)


class PanelLocalizationTests(unittest.TestCase):
    def test_settings_catalog_parity(self):
        english = read_catalog("settings_en_us.inc")
        portuguese = read_catalog("settings_pt_br.inc")
        self.assertEqual(english.keys(), portuguese.keys())
        for key in english:
            with self.subTest(key=key):
                self.assertTrue(english[key])
                self.assertTrue(portuguese[key])
                self.assertEqual(set(PLACEHOLDER.findall(english[key])),
                                 set(PLACEHOLDER.findall(portuguese[key])))

    def test_catalog_parity(self):
        english = read_catalog("panel_en_us.inc")
        portuguese = read_catalog("panel_pt_br.inc")
        self.assertEqual(english.keys(), portuguese.keys())
        for key in english:
            with self.subTest(key=key):
                self.assertTrue(english[key])
                self.assertTrue(portuguese[key])
                self.assertEqual(set(PLACEHOLDER.findall(english[key])),
                                 set(PLACEHOLDER.findall(portuguese[key])))

    def test_panel_messages_are_present(self):
        english = read_catalog("panel_en_us.inc")
        source = "\n".join((DESKTOP / name).read_text(encoding="utf-8") for name in (
            "downloads_panel.cpp", "library_panel.cpp", "network_lab_panel.cpp"))
        keys = set(re.findall(r'"(panel\.[a-z_.]+)"', source))
        for key in keys:
            with self.subTest(key=key):
                self.assertTrue(key in english or
                                (key + ".one" in english and key + ".other" in english))


if __name__ == "__main__":
    unittest.main()
