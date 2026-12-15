#include "../apps/desktop/chrome_localization.h"
#include "core/localization/localization.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

using openbrowser::core::localization::CatalogEntry;
using openbrowser::core::localization::Locale;
using openbrowser::core::localization::ValidateCatalogs;
using openbrowser::desktop::ChromeText;
using openbrowser::desktop::ChromeTitleText;

constexpr CatalogEntry kEnglish[] = {
#include "../src/core/localization/chrome_en_us.inc"
};
constexpr CatalogEntry kPortuguese[] = {
#include "../src/core/localization/chrome_pt_br.inc"
};

void Require(const bool condition, const std::string_view message) {
    if (!condition) {
        std::cerr << "Assertion failed: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    Require(ValidateCatalogs(kEnglish, kPortuguese).empty(), "chrome catalogs have matching keys and placeholders");
    for (const auto& entry : kEnglish) {
        Require(ChromeText(Locale::EnUs, entry.key) == entry.value, "English chrome entry is in the built-in catalog");
    }
    for (const auto& entry : kPortuguese) {
        Require(ChromeText(Locale::PtBr, entry.key) == entry.value, "Portuguese chrome entry is in the built-in catalog");
    }
    Require(ChromeText(Locale::PtBr, "chrome.back.name") == "Voltar", "back button is translated");
    Require(ChromeText(Locale::PtBr, "chrome.reload.tip") == "Recarregar a p\u00e1gina atual",
            "reload tooltip is translated");
    Require(ChromeTitleText(Locale::PtBr, "chrome.tab.close", "Example {title}") ==
                "Fechar aba ativa Example {title}",
            "tab titles are inserted without interpreting braces in page titles");
    Require(ChromeTitleText(Locale::EnUs, "chrome.tab.active", "Example") == "Example, active tab",
            "English accessible tab name is preserved");
    std::cout << "Native chrome localization tests passed.\n";
    return 0;
}
