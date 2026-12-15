#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace openbrowser::core::localization {

enum class Locale {
    EnUs,
    PtBr,
};

struct CatalogEntry {
    std::string_view key;
    std::string_view value;
};

struct Argument {
    std::string_view name;
    std::string_view value;
};

enum class CatalogIssueKind {
    DuplicateEnglishKey,
    DuplicateTranslationKey,
    MissingTranslationKey,
    ExtraTranslationKey,
    InvalidEnglishPlaceholders,
    InvalidTranslationPlaceholders,
    PlaceholderMismatch,
};

struct CatalogIssue {
    CatalogIssueKind kind;
    std::string key;
};

// Locale parsing is explicit and does not consult the process environment.
// Unknown tags resolve to English (en-US).
[[nodiscard]] Locale ResolveLocale(std::string_view locale_tag);

// Uses the first supported preferred language, then the system locale, then
// en-US. The caller supplies inputs so resolution remains deterministic.
[[nodiscard]] Locale DetectLocale(
    std::span<const std::string_view> preferred_languages,
    std::string_view system_locale);

// Explicit preferences override the platform locale. Unknown preferences use
// the system locale, matching the settings default.
[[nodiscard]] Locale ResolveLanguagePreference(std::string_view preference, Locale system_locale) noexcept;

[[nodiscard]] std::span<const CatalogEntry> EnglishCatalog() noexcept;
[[nodiscard]] std::span<const CatalogEntry> PortugueseBrazilCatalog() noexcept;
[[nodiscard]] std::span<const CatalogEntry> CatalogFor(Locale locale) noexcept;

// Missing translated keys fall back to English. Unknown keys are returned as
// their key so callers retain a visible, deterministic diagnostic.
[[nodiscard]] std::string Translate(
    Locale locale,
    std::string_view key,
    std::span<const Argument> arguments = {});

// Catalog overload used by embedders and tests that assemble catalogs outside
// the built-in en-US / pt-BR pair.
[[nodiscard]] std::string TranslateFromCatalogs(
    Locale locale,
    std::string_view key,
    std::span<const CatalogEntry> english,
    std::span<const CatalogEntry> translation,
    std::span<const Argument> arguments = {});

// Plural messages use explicit `<key>.one` and `<key>.other` catalog entries.
// Exactly one selects `one`; every other count selects `other`. `count` is
// automatically available as a named interpolation argument.
[[nodiscard]] std::string TranslatePlural(
    Locale locale,
    std::string_view key,
    unsigned long long count,
    std::span<const Argument> arguments = {});

// Checks duplicate keys, key parity, well-formed `{name}` placeholders, and
// placeholder parity. Empty result means the catalogs are consistent.
[[nodiscard]] std::vector<CatalogIssue> ValidateCatalogs(
    std::span<const CatalogEntry> english,
    std::span<const CatalogEntry> translation);

}  // namespace openbrowser::core::localization
