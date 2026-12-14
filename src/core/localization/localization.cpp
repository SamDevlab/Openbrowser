#include "core/localization/localization.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace openbrowser::core::localization {

namespace {

constexpr CatalogEntry kEnglishCatalog[] = {
    {"app.name", "Openbrowser"},
    {"action.cancel", "Cancel"},
    {"action.close", "Close"},
    {"action.save", "Save"},
    {"settings.title", "Settings"},
    {"settings.language", "Language"},
    {"navigation.back", "Go back"},
    {"navigation.forward", "Go forward"},
    {"downloads.title", "Downloads"},
    {"downloads.empty", "No downloads yet"},
    {"tabs.open.one", "{count} open tab"},
    {"tabs.open.other", "{count} open tabs"},
    {"downloads.pending.one", "{count} download is in progress"},
    {"downloads.pending.other", "{count} downloads are in progress"},
};

constexpr CatalogEntry kPortugueseBrazilCatalog[] = {
    {"app.name", "Openbrowser"},
    {"action.cancel", "Cancelar"},
    {"action.close", "Fechar"},
    {"action.save", "Salvar"},
    {"settings.title", "Configura\u00e7\u00f5es"},
    {"settings.language", "Idioma"},
    {"navigation.back", "Voltar"},
    {"navigation.forward", "Avan\u00e7ar"},
    {"downloads.title", "Downloads"},
    {"downloads.empty", "Nenhum download ainda"},
    {"tabs.open.one", "{count} aba aberta"},
    {"tabs.open.other", "{count} abas abertas"},
    {"downloads.pending.one", "{count} download em andamento"},
    {"downloads.pending.other", "{count} downloads em andamento"},
};

bool IsAsciiWhitespace(const char character) noexcept {
    return character == ' ' || character == '\t' || character == '\n' || character == '\r' ||
           character == '\f' || character == '\v';
}

char LowerAscii(const char character) noexcept {
    if (character >= 'A' && character <= 'Z') {
        return static_cast<char>(character - 'A' + 'a');
    }
    return character;
}

std::string_view Trim(std::string_view value) noexcept {
    while (!value.empty() && IsAsciiWhitespace(value.front())) {
        value.remove_prefix(1);
    }
    while (!value.empty() && IsAsciiWhitespace(value.back())) {
        value.remove_suffix(1);
    }
    return value;
}

std::string NormalizeTag(const std::string_view locale_tag) {
    const auto trimmed = Trim(locale_tag);
    std::string normalized;
    normalized.reserve(trimmed.size());
    for (const char character : trimmed) {
        if (character == '_') {
            normalized.push_back('-');
        } else {
            normalized.push_back(LowerAscii(character));
        }
    }
    return normalized;
}

std::optional<Locale> ParseSupportedLocale(const std::string_view locale_tag) {
    const auto normalized = NormalizeTag(locale_tag);
    if (normalized == "pt" || normalized == "pt-br") {
        return Locale::PtBr;
    }
    if (normalized == "en" || normalized == "en-us" || normalized.starts_with("en-")) {
        return Locale::EnUs;
    }
    return std::nullopt;
}

std::span<const CatalogEntry> Entries(const Locale locale) noexcept {
    if (locale == Locale::PtBr) {
        return PortugueseBrazilCatalog();
    }
    return EnglishCatalog();
}

const CatalogEntry* FindEntry(
    const std::span<const CatalogEntry> entries,
    const std::string_view key) noexcept {
    const auto found = std::find_if(entries.begin(), entries.end(), [key](const CatalogEntry& entry) {
        return entry.key == key;
    });
    return found == entries.end() ? nullptr : &*found;
}

std::optional<std::set<std::string>> Placeholders(const std::string_view value) {
    std::set<std::string> result;
    std::size_t position = 0;
    while (position < value.size()) {
        if (value[position] == '}') {
            return std::nullopt;
        }
        if (value[position] != '{') {
            ++position;
            continue;
        }

        const auto close = value.find('}', position + 1);
        if (close == std::string_view::npos || close == position + 1) {
            return std::nullopt;
        }
        const auto name = value.substr(position + 1, close - position - 1);
        if (std::any_of(name.begin(), name.end(), [](const char character) {
                return IsAsciiWhitespace(character) ||
                       character == '{' || character == '}';
            })) {
            return std::nullopt;
        }
        result.emplace(name);
        position = close + 1;
    }
    return result;
}

std::string Interpolate(
    const std::string_view value,
    const std::span<const Argument> arguments) {
    std::string output;
    output.reserve(value.size());
    std::size_t position = 0;
    while (position < value.size()) {
        if (value[position] != '{') {
            output.push_back(value[position]);
            ++position;
            continue;
        }
        const auto close = value.find('}', position + 1);
        if (close == std::string_view::npos) {
            output.append(value.substr(position));
            break;
        }
        const auto name = value.substr(position + 1, close - position - 1);
        const auto argument = std::find_if(arguments.begin(), arguments.end(), [name](const Argument& item) {
            return item.name == name;
        });
        if (argument == arguments.end()) {
            output.append(value.substr(position, close - position + 1));
        } else {
            output.append(argument->value);
        }
        position = close + 1;
    }
    return output;
}

}  // namespace

Locale ResolveLocale(const std::string_view locale_tag) {
    const auto parsed = ParseSupportedLocale(locale_tag);
    return parsed.value_or(Locale::EnUs);
}

Locale DetectLocale(
    const std::span<const std::string_view> preferred_languages,
    const std::string_view system_locale) {
    for (const auto language : preferred_languages) {
        if (const auto parsed = ParseSupportedLocale(language); parsed.has_value()) {
            return *parsed;
        }
    }
    return ResolveLocale(system_locale);
}

std::span<const CatalogEntry> EnglishCatalog() noexcept {
    return kEnglishCatalog;
}

std::span<const CatalogEntry> PortugueseBrazilCatalog() noexcept {
    return kPortugueseBrazilCatalog;
}

std::span<const CatalogEntry> CatalogFor(const Locale locale) noexcept {
    return Entries(locale);
}

std::string Translate(
    const Locale locale,
    const std::string_view key,
    const std::span<const Argument> arguments) {
    return TranslateFromCatalogs(locale, key, EnglishCatalog(), Entries(locale), arguments);
}

std::string TranslateFromCatalogs(
    const Locale locale,
    const std::string_view key,
    const std::span<const CatalogEntry> english,
    const std::span<const CatalogEntry> translation,
    const std::span<const Argument> arguments) {
    const auto* entry = locale == Locale::EnUs ? FindEntry(english, key) : FindEntry(translation, key);
    if (entry == nullptr && locale != Locale::EnUs) {
        entry = FindEntry(english, key);
    }
    if (entry == nullptr) {
        return std::string(key);
    }
    return Interpolate(entry->value, arguments);
}

std::string TranslatePlural(
    const Locale locale,
    const std::string_view key,
    const unsigned long long count,
    const std::span<const Argument> arguments) {
    std::string form_key(key);
    form_key += count == 1ULL ? ".one" : ".other";

    std::string count_text;
    char count_buffer[32] = {};
    const auto converted = std::to_chars(count_buffer, count_buffer + sizeof(count_buffer), count);
    if (converted.ec == std::errc{}) {
        count_text.assign(count_buffer, converted.ptr);
    }

    std::vector<Argument> with_count;
    with_count.reserve(arguments.size() + 1);
    with_count.push_back({"count", count_text});
    for (const auto& argument : arguments) {
        if (argument.name != "count") {
            with_count.push_back(argument);
        }
    }
    return Translate(locale, form_key, with_count);
}

std::vector<CatalogIssue> ValidateCatalogs(
    const std::span<const CatalogEntry> english,
    const std::span<const CatalogEntry> translation) {
    std::vector<CatalogIssue> issues;
    std::map<std::string, std::string_view> english_by_key;
    std::map<std::string, std::string_view> translation_by_key;

    for (const auto& entry : english) {
        const auto [iterator, inserted] = english_by_key.emplace(std::string(entry.key), entry.value);
        (void)iterator;
        if (!inserted) {
            issues.push_back({CatalogIssueKind::DuplicateEnglishKey, std::string(entry.key)});
        }
    }
    for (const auto& entry : translation) {
        const auto [iterator, inserted] = translation_by_key.emplace(std::string(entry.key), entry.value);
        (void)iterator;
        if (!inserted) {
            issues.push_back({CatalogIssueKind::DuplicateTranslationKey, std::string(entry.key)});
        }
    }

    for (const auto& [key, english_value] : english_by_key) {
        const auto translated = translation_by_key.find(key);
        if (translated == translation_by_key.end()) {
            issues.push_back({CatalogIssueKind::MissingTranslationKey, key});
            continue;
        }
        const auto english_placeholders = Placeholders(english_value);
        const auto translated_placeholders = Placeholders(translated->second);
        if (!english_placeholders.has_value()) {
            issues.push_back({CatalogIssueKind::InvalidEnglishPlaceholders, key});
        }
        if (!translated_placeholders.has_value()) {
            issues.push_back({CatalogIssueKind::InvalidTranslationPlaceholders, key});
        }
        if (english_placeholders.has_value() && translated_placeholders.has_value() &&
            *english_placeholders != *translated_placeholders) {
            issues.push_back({CatalogIssueKind::PlaceholderMismatch, key});
        }
    }
    for (const auto& [key, value] : translation_by_key) {
        (void)value;
        if (!english_by_key.contains(key)) {
            issues.push_back({CatalogIssueKind::ExtraTranslationKey, key});
        }
    }
    return issues;
}

}  // namespace openbrowser::core::localization
