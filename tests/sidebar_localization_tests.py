"""Check the sidebar, Focus, find and bookmark message catalogs."""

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
    if len(entries) != len(source.splitlines()) or len(dict(entries)) != len(entries):
        raise AssertionError(f"Invalid or duplicate entry in {name}")
    return dict(entries)


class SidebarLocalizationTests(unittest.TestCase):
    def test_catalog_parity(self):
        english = read_catalog("sidebar_en_us.inc")
        portuguese = read_catalog("sidebar_pt_br.inc")
        self.assertEqual(english.keys(), portuguese.keys())
        for key in english:
            with self.subTest(key=key):
                self.assertTrue(english[key])
                self.assertTrue(portuguese[key])
                self.assertEqual(set(PLACEHOLDER.findall(english[key])),
                                 set(PLACEHOLDER.findall(portuguese[key])))

    def test_call_sites_have_messages(self):
        english = read_catalog("sidebar_en_us.inc")
        files = ("aura_sidebar.cpp", "focus_sidebar.cpp", "find_bar.cpp", "bookmarks_bar.cpp")
        source = "\n".join((DESKTOP / name).read_text(encoding="utf-8") for name in files)
        keys = set(re.findall(r'"((?:sidebar|focus|find|bookmarks)\.[a-z_.]+)"', source))
        self.assertTrue(keys)
        self.assertFalse(keys - english.keys())


if __name__ == "__main__":
    unittest.main()
