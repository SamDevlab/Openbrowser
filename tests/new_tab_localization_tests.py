"""Check that the local New Tab template and both catalogs stay in sync."""

import re
import unittest
from collections import Counter
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PAGE = (ROOT / "apps/desktop/internal_pages.cpp").read_text(encoding="utf-8")
CATALOG = (ROOT / "src/core/localization/localization.cpp").read_text(encoding="utf-8")


class NewTabLocalizationTests(unittest.TestCase):
    def test_template_tokens_have_one_replacement(self):
        template = re.search(
            r'constexpr char kNewTabHtmlTemplate\[\] = R"html\((.*?)\)html";',
            PAGE,
            re.DOTALL,
        )
        self.assertIsNotNone(template)
        tokens = set(re.findall(r"\{\{([A-Z_]+)\}\}", template.group(1)))
        render = PAGE.split("std::string RenderNewTabHtml(", 1)[1].split(
            "std::string AppearanceKey(", 1
        )[0]
        messages = re.findall(
            r'replace_message\("\{\{([A-Z_]+)\}\}",\s*"([^"]+)"\)', render
        )
        direct = re.findall(r'ReplaceAll\(html,\s*"\{\{([A-Z_]+)\}\}"', render)
        replacements = [token for token, _ in messages] + direct
        self.assertEqual(len(replacements), len(set(replacements)))
        self.assertEqual(tokens, set(replacements))
        self.assertIn("HTML_LANG", tokens)

    def test_message_keys_exist_once_in_each_catalog(self):
        render = PAGE.split("std::string RenderNewTabHtml(", 1)[1].split(
            "std::string AppearanceKey(", 1
        )[0]
        keys = set(re.findall(
            r'replace_message\("\{\{[A-Z_]+\}\}",\s*"([^"]+)"\)', render
        ))
        for catalog_name in ("kEnglishCatalog", "kPortugueseBrazilCatalog"):
            with self.subTest(catalog=catalog_name):
                match = re.search(
                    rf"constexpr CatalogEntry {catalog_name}\[\] = \{{(.*?)\n\}};",
                    CATALOG,
                    re.DOTALL,
                )
                self.assertIsNotNone(match)
                counts = Counter(re.findall(r'\{"(newtab\.[^"]+)",', match.group(1)))
                self.assertEqual(set(counts), keys)
                self.assertTrue(all(count == 1 for count in counts.values()))


if __name__ == "__main__":
    unittest.main()
