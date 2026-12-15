#pragma once

#include "core/localization/localization.h"

#include <array>
#include <string>
#include <string_view>

namespace openbrowser::desktop {

[[nodiscard]] inline std::string ChromeText(
    const core::localization::Locale locale, const std::string_view key) {
    return core::localization::Translate(locale, key);
}

[[nodiscard]] inline std::string ChromeTitleText(
    const core::localization::Locale locale, const std::string_view key,
    const std::string_view title) {
    const std::array<core::localization::Argument, 1> arguments = {{{"title", title}}};
    return core::localization::Translate(locale, key, arguments);
}

}  // namespace openbrowser::desktop
