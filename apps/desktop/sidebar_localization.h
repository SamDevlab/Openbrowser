#pragma once

#include "panel_localization.h"

#include <array>
#include <string>
#include <string_view>

namespace openbrowser::desktop {

[[nodiscard]] inline std::string SidebarText(
    const std::string_view key, const std::string_view value) {
    const std::array<core::localization::Argument, 1> arguments = {{{"value", value}}};
    return PanelText(key, arguments);
}

}  // namespace openbrowser::desktop
