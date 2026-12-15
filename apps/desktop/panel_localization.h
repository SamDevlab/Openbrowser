#pragma once

#include "core/localization/localization.h"

#include <atomic>
#include <string>
#include <string_view>

namespace openbrowser::desktop {

// Desktop panels share the selected locale. The settings owner updates it
// before panels are shown and when the language preference changes.
inline std::atomic<core::localization::Locale> panel_locale{core::localization::Locale::EnUs};

inline void SetPanelLocale(const core::localization::Locale locale) noexcept {
    panel_locale.store(locale);
}

[[nodiscard]] inline core::localization::Locale PanelLocale() noexcept {
    return panel_locale.load();
}

[[nodiscard]] inline std::string PanelText(
    const std::string_view key, const std::span<const core::localization::Argument> arguments = {}) {
    return core::localization::Translate(panel_locale.load(), key, arguments);
}

[[nodiscard]] inline std::string PanelPlural(
    const std::string_view key, const unsigned long long count) {
    return core::localization::TranslatePlural(panel_locale.load(), key, count);
}

}  // namespace openbrowser::desktop
