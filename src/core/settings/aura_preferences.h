#pragma once

#include "core/settings/settings.h"
#include "core/workspaces/workspace.h"

#include <string_view>

namespace openbrowser::core {

[[nodiscard]] inline std::string NormalizeAuraThemePack(std::string_view pack) {
    if (pack == "focus" || pack == "calm" || pack == "contrast") return std::string(pack);
    return "inherit";
}

// Packs override only visual settings. Browser behavior and privacy settings
// always remain global.
[[nodiscard]] inline BrowserSettings ResolveAuraSettings(BrowserSettings settings, const Workspace* workspace) {
    if (!workspace) return settings;
    const auto& pack = workspace->aura_theme_pack;
    if (pack == "focus") {
        settings.appearance_theme = "dark";
        settings.appearance_accent = "blue";
        settings.aura_sidebar_state = "compact";
        settings.new_tab_wallpaper = "midnight";
        settings.new_tab_show_shortcuts = true;
        settings.new_tab_show_context = false;
    } else if (pack == "calm") {
        settings.appearance_theme = "light";
        settings.appearance_accent = "green";
        settings.aura_sidebar_state = "expanded";
        settings.new_tab_wallpaper = "soft";
        settings.new_tab_show_shortcuts = true;
        settings.new_tab_show_context = true;
    } else if (pack == "contrast") {
        settings.appearance_theme = "dark";
        settings.appearance_accent = "rose";
        settings.aura_sidebar_state = "compact";
        settings.new_tab_wallpaper = "midnight";
        settings.new_tab_show_shortcuts = true;
        settings.new_tab_show_context = true;
    }
    return settings;
}

}  // namespace openbrowser::core
