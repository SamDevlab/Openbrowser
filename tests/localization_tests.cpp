#include "core/localization/localization.h"
#include "core/localization/format.h"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using openbrowser::core::localization::Argument;
using openbrowser::core::localization::CatalogEntry;
using openbrowser::core::localization::CatalogIssueKind;
using openbrowser::core::localization::DetectLocale;
using openbrowser::core::localization::EnglishCatalog;
using openbrowser::core::localization::Locale;
using openbrowser::core::localization::PortugueseBrazilCatalog;
using openbrowser::core::localization::ResolveLocale;
using openbrowser::core::localization::ResolveLanguagePreference;
using openbrowser::core::localization::Translate;
using openbrowser::core::localization::TranslateFromCatalogs;
using openbrowser::core::localization::TranslatePlural;
using openbrowser::core::localization::ValidateCatalogs;

void Require(const bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "Assertion failed: " << message << std::endl;
        std::exit(1);
    }
}

void TestLocaleResolutionAndDetection() {
    Require(ResolveLocale("pt-BR") == Locale::PtBr, "canonical Brazilian Portuguese tag resolves");
    Require(ResolveLocale(" PT_br ") == Locale::PtBr, "case and underscore variants resolve deterministically");
    Require(ResolveLocale("en-GB") == Locale::EnUs, "English variants use the en-US catalog");
    Require(ResolveLocale("pt-PT") == Locale::EnUs, "unsupported Portuguese region falls back to en-US");
    Require(ResolveLocale("fr-FR") == Locale::EnUs, "unknown locale falls back to en-US");

    constexpr std::array<std::string_view, 3> preferences = {"fr-FR", "pt-BR", "en-US"};
    Require(DetectLocale(preferences, "en-US") == Locale::PtBr,
            "detection chooses the first supported preferred language");
    constexpr std::array<std::string_view, 1> unsupported = {"fr-FR"};
    Require(DetectLocale(unsupported, "pt_BR") == Locale::PtBr,
            "detection uses the system locale after unsupported preferences");
    Require(DetectLocale(unsupported, "de-DE") == Locale::EnUs,
            "detection has an English default when no locale is supported");
}

void TestLanguagePreferenceResolution() {
    Require(ResolveLanguagePreference("system", Locale::PtBr) == Locale::PtBr,
            "system preference uses the platform locale");
    Require(ResolveLanguagePreference("system", ResolveLocale("fr-FR")) == Locale::EnUs,
            "unsupported system language falls back to English");
    Require(ResolveLanguagePreference("en-US", Locale::PtBr) == Locale::EnUs,
            "explicit English overrides the system locale");
    Require(ResolveLanguagePreference("pt-BR", Locale::EnUs) == Locale::PtBr,
            "explicit Portuguese overrides the system locale");
    Require(ResolveLanguagePreference("invalid", Locale::PtBr) == Locale::PtBr,
            "unknown preference uses the system locale");
}

void TestTranslationAndFallback() {
    Require(Translate(Locale::EnUs, "settings.title") == "Settings", "English catalog translates a key");
    Require(Translate(Locale::PtBr, "settings.title") == "Configura\u00e7\u00f5es",
            "Brazilian Portuguese catalog translates a key");
    Require(Translate(Locale::PtBr, "not.a.catalog.key") == "not.a.catalog.key",
            "unknown keys remain visible to callers");

    constexpr std::array<CatalogEntry, 2> english = {{{"greeting", "Hello, {name}!"}, {"farewell", "Goodbye"}}};
    constexpr std::array<CatalogEntry, 1> portuguese = {{{"greeting", "Ol\u00e1, {name}!"}}};
    constexpr std::array<Argument, 1> arguments = {{{"name", "Ada"}}};
    Require(TranslateFromCatalogs(Locale::PtBr, "greeting", english, portuguese, arguments) == "Ol\u00e1, Ada!",
            "named interpolation substitutes a translated placeholder");
    Require(TranslateFromCatalogs(Locale::PtBr, "farewell", english, portuguese) == "Goodbye",
            "missing translation falls back to English");
    Require(TranslateFromCatalogs(Locale::PtBr, "greeting", english, portuguese) == "Ol\u00e1, {name}!",
            "missing interpolation arguments remain visibly unresolved");
}

void TestExplicitPluralForms() {
    Require(TranslatePlural(Locale::EnUs, "tabs.open", 1) == "1 open tab",
            "one selects the explicit singular entry");
    Require(TranslatePlural(Locale::EnUs, "tabs.open", 4) == "4 open tabs",
            "other counts select the explicit plural entry");
    Require(TranslatePlural(Locale::PtBr, "tabs.open", 0) == "0 abas abertas",
            "zero selects the explicit other entry");
    Require(TranslatePlural(Locale::PtBr, "downloads.pending", 2) == "2 downloads em andamento",
            "plural interpolation supplies the count argument");
}

void TestSettingsInterfaceTranslations() {
    constexpr std::array<std::string_view, 6> keys = {
        "settings.personalization", "settings.appearance", "settings.behavior",
        "settings.home_placeholder", "settings.search_empty", "settings.language_saved"};
    for (const auto key : keys) {
        const auto english = Translate(Locale::EnUs, key);
        const auto portuguese = Translate(Locale::PtBr, key);
        Require(english != key && portuguese != key && english != portuguese,
                "Settings text is available in both languages");
    }
    constexpr std::array<Argument, 1> value = {{{"value", "Escuro"}}};
    Require(Translate(Locale::PtBr, "settings.theme", value) == "Tema: Escuro",
            "Settings labels interpolate the selected value");
    Require(Translate(Locale::PtBr, "settings.value.dark") == "Escuro",
            "Settings values are translated");
}

void TestLocaleFormatting() {
    using namespace openbrowser::core::localization;
    Require(FormatNumber(Locale::EnUs, 1234567) == "1,234,567", "English number grouping");
    Require(FormatNumber(Locale::PtBr, 1234567) == "1.234.567", "Portuguese number grouping");
    Require(FormatByteSize(Locale::EnUs, 1536) == "1.5 KiB", "English binary size");
    Require(FormatByteSize(Locale::PtBr, 1536) == "1,5 KiB", "Portuguese binary size");
    Require(FormatByteSize(Locale::PtBr, 0) == "0 B", "zero byte size");
    Require(FormatDate(Locale::EnUs, 2024, 2, 29) == "02/29/2024", "English date");
    Require(FormatDate(Locale::PtBr, 2024, 2, 29) == "29/02/2024", "Portuguese date");
    Require(!FormatDate(Locale::PtBr, 1900, 2, 29), "invalid century leap day rejected");
    Require(!FormatDate(Locale::EnUs, 2024, 13, 1), "invalid month rejected");
}

void TestNewTabInterfaceTranslations() {
    using MessagePair = std::pair<std::string_view, std::string_view>;
    constexpr std::array<MessagePair, 27> messages = {{
        {"newtab.title", "Nova aba"},
        {"newtab.tagline", "Seu navegador, seu espa\u00e7o."},
        {"newtab.search.label", "Pesquise na barra de endere\u00e7os"},
        {"newtab.search.title", "Pesquise ou insira um endere\u00e7o"},
        {"newtab.search.hint", "Comece a digitar - a barra de endere\u00e7os j\u00e1 est\u00e1 em foco."},
        {"newtab.quick_access", "Acesso r\u00e1pido"},
        {"newtab.open_in_tab", "Abrir nesta aba"},
        {"newtab.browser_context", "Contexto do navegador"},
        {"newtab.context.title", "Mantenha a web em primeiro plano"},
        {"newtab.aura_sidebar", "Barra lateral Aura"},
        {"newtab.command_center", "Central de comandos"},
        {"newtab.customize", "Personalizar esta aba"},
        {"newtab.wallpaper", "Papel de parede"},
        {"newtab.wallpaper.aura", "Aura"},
        {"newtab.wallpaper.midnight", "Meia-noite"},
        {"newtab.wallpaper.soft", "Suave"},
        {"newtab.use_aura", "Usar papel de parede Aura"},
        {"newtab.use_midnight", "Usar papel de parede Meia-noite"},
        {"newtab.use_soft", "Usar papel de parede Suave"},
        {"newtab.modules", "M\u00f3dulos"},
        {"newtab.show_quick_access", "Mostrar acesso r\u00e1pido"},
        {"newtab.show_hints", "Mostrar dicas do navegador"},
        {"newtab.browser_hints", "Dicas do navegador"},
        {"newtab.preferences_note", "Os padr\u00f5es persistentes s\u00e3o controlados em Configura\u00e7\u00f5es - Personaliza\u00e7\u00e3o. As altera\u00e7\u00f5es aqui ficam locais a esta aba."},
        {"newtab.principle.personal", "Pessoal"},
        {"newtab.principle.focused", "Focado"},
        {"newtab.principle.elegant", "Elegante"},
    }};

    for (const auto& [key, expected_pt_br] : messages) {
        const std::string english = Translate(Locale::EnUs, key);
        const std::string portuguese = Translate(Locale::PtBr, key);
        Require(!english.empty(), "New Tab English message exists");
        Require(portuguese == expected_pt_br, "New Tab Brazilian Portuguese text is translated");
        Require(english == expected_pt_br || portuguese != english,
                "New Tab copy is translated except for the Aura product name");
    }
    Require(Translate(Locale::EnUs, "newtab.title") == "New Tab",
            "New Tab English title remains the canonical source");
}

bool HasIssue(const std::vector<openbrowser::core::localization::CatalogIssue>& issues,
              const CatalogIssueKind kind,
              const std::string& key) {
    for (const auto& issue : issues) {
        if (issue.kind == kind && issue.key == key) {
            return true;
        }
    }
    return false;
}

void TestCatalogParityValidation() {
    Require(ValidateCatalogs(EnglishCatalog(), PortugueseBrazilCatalog()).empty(),
            "built-in catalogs have unique, matching keys and placeholders");

    constexpr std::array<CatalogEntry, 3> english = {{{"hello", "Hi {name}"},
                                                       {"hello", "Duplicate"},
                                                       {"bye", "Bye"}}};
    constexpr std::array<CatalogEntry, 3> translation = {{{"hello", "Ol\u00e1 {person"},
                                                           {"extra", "Extra"},
                                                           {"extra", "Duplicate"}}};
    const auto issues = ValidateCatalogs(english, translation);
    Require(HasIssue(issues, CatalogIssueKind::DuplicateEnglishKey, "hello"), "duplicate English keys are found");
    Require(HasIssue(issues, CatalogIssueKind::DuplicateTranslationKey, "extra"),
            "duplicate translation keys are found");
    Require(HasIssue(issues, CatalogIssueKind::MissingTranslationKey, "bye"), "missing translation keys are found");
    Require(HasIssue(issues, CatalogIssueKind::ExtraTranslationKey, "extra"), "extra translation keys are found");
    Require(HasIssue(issues, CatalogIssueKind::InvalidTranslationPlaceholders, "hello"),
            "malformed translation placeholders are found");

    constexpr std::array<CatalogEntry, 1> valid_english = {{{"welcome", "Welcome, {name}"}}};
    constexpr std::array<CatalogEntry, 1> mismatch = {{{"welcome", "Bem-vindo, {person}"}}};
    const auto mismatch_issues = ValidateCatalogs(valid_english, mismatch);
    Require(HasIssue(mismatch_issues, CatalogIssueKind::PlaceholderMismatch, "welcome"),
            "placeholder name parity is checked");
}

}  // namespace

int main() {
    TestLocaleResolutionAndDetection();
    TestLanguagePreferenceResolution();
    TestTranslationAndFallback();
    TestExplicitPluralForms();
    TestSettingsInterfaceTranslations();
    TestLocaleFormatting();
    TestNewTabInterfaceTranslations();
    TestCatalogParityValidation();
    std::cout << "All localization tests passed successfully." << std::endl;
    return 0;
}
