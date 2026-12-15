#include "system_ui_language.h"

#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace openbrowser::desktop {
namespace {

core::localization::Locale DetectFromTags(
    const std::vector<std::string>& tags, const std::string_view system_locale) {
    std::vector<std::string_view> views;
    views.reserve(tags.size());
    for (const auto& tag : tags) views.emplace_back(tag);
    return core::localization::DetectLocale(views, system_locale);
}

#if defined(_WIN32)
std::string NarrowLanguageTag(const wchar_t* tag) {
    std::string result;
    while (*tag != L'\0') {
        if (*tag > 127) return {};
        result.push_back(static_cast<char>(*tag++));
    }
    return result;
}
#else
std::string PosixLanguageTag(std::string_view tag) {
    return std::string(tag.substr(0, tag.find_first_of(".@")));
}
#endif

}  // namespace

core::localization::Locale SystemUiLocale() {
    std::vector<std::string> preferred;
#if defined(_WIN32)
    ULONG count = 0;
    ULONG size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 0) {
        std::vector<wchar_t> buffer(size);
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size)) {
            const wchar_t* tag = buffer.data();
            for (ULONG i = 0; i < count && *tag != L'\0'; ++i) {
                preferred.push_back(NarrowLanguageTag(tag));
                while (*tag != L'\0') ++tag;
                ++tag;
            }
        }
    }
    wchar_t fallback[LOCALE_NAME_MAX_LENGTH]{};
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT),
                         fallback, LOCALE_NAME_MAX_LENGTH, 0) > 0) {
        return DetectFromTags(preferred, NarrowLanguageTag(fallback));
    }
    return DetectFromTags(preferred, {});
#else
    if (const char* language = std::getenv("LANGUAGE"); language != nullptr) {
        std::string_view list(language);
        while (!list.empty()) {
            const auto separator = list.find(':');
            preferred.push_back(PosixLanguageTag(list.substr(0, separator)));
            if (separator == std::string_view::npos) break;
            list.remove_prefix(separator + 1);
        }
    }
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        if (const char* value = std::getenv(name); value != nullptr && *value != '\0') {
            return DetectFromTags(preferred, PosixLanguageTag(value));
        }
    }
    return DetectFromTags(preferred, {});
#endif
}

}  // namespace openbrowser::desktop
