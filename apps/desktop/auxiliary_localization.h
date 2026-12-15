#pragma once

#include "core/capabilities/permission_request.h"
#include "core/commands/action_registry.h"
#include "core/localization/localization.h"

#include <array>
#include <string>
#include <string_view>

namespace openbrowser::desktop {

[[nodiscard]] inline std::string AuxiliaryText(
    const core::localization::Locale locale, const std::string_view key) {
    return core::localization::Translate(locale, key);
}

[[nodiscard]] inline core::ActionDefinition LocalizeAction(
    const core::localization::Locale locale, core::ActionDefinition action) {
    const auto localize = [locale, &action](const char* suffix, const std::string& fallback) {
        const std::string key = "aux.action." + action.id + suffix;
        const auto translated = AuxiliaryText(locale, key);
        return translated == key ? fallback : translated;
    };
    action.title = localize(".title", action.title);
    action.description = localize(".description", action.description);
    return action;
}

[[nodiscard]] inline std::string AuxiliaryCategory(
    const core::localization::Locale locale, const core::ActionCategory category) {
    using core::ActionCategory;
    switch (category) {
        case ActionCategory::Navigation: return AuxiliaryText(locale, "aux.category.navigation");
        case ActionCategory::Workspaces: return AuxiliaryText(locale, "aux.category.workspaces");
        case ActionCategory::Focus: return AuxiliaryText(locale, "aux.category.focus");
        case ActionCategory::NetworkLab: return AuxiliaryText(locale, "aux.category.network");
        case ActionCategory::Privacy: return AuxiliaryText(locale, "aux.category.privacy");
        case ActionCategory::Settings: return AuxiliaryText(locale, "aux.category.settings");
    }
    return AuxiliaryText(locale, "aux.category.navigation");
}

[[nodiscard]] inline std::string AuxiliaryCapability(
    const core::localization::Locale locale, const core::Capability capability) {
    using core::Capability;
    switch (capability) {
        case Capability::PageNetwork: return AuxiliaryText(locale, "aux.capability.page_network");
        case Capability::UpdateCheck: return AuxiliaryText(locale, "aux.capability.update_check");
        case Capability::FilterUpdate: return AuxiliaryText(locale, "aux.capability.filter_update");
        case Capability::Sync: return AuxiliaryText(locale, "aux.capability.sync");
        case Capability::Dns: return AuxiliaryText(locale, "aux.capability.dns");
        case Capability::Torrent: return AuxiliaryText(locale, "aux.capability.torrent");
        case Capability::CrashReport: return AuxiliaryText(locale, "aux.capability.crash_report");
        case Capability::ExternalService: return AuxiliaryText(locale, "aux.capability.external_service");
        case Capability::Camera: return AuxiliaryText(locale, "aux.capability.camera");
        case Capability::Microphone: return AuxiliaryText(locale, "aux.capability.microphone");
        case Capability::Geolocation: return AuxiliaryText(locale, "aux.capability.geolocation");
        case Capability::Notifications: return AuxiliaryText(locale, "aux.capability.notifications");
        case Capability::ClipboardRead: return AuxiliaryText(locale, "aux.capability.clipboard_read");
        case Capability::ClipboardWrite: return AuxiliaryText(locale, "aux.capability.clipboard_write");
        case Capability::PersistentStorage: return AuxiliaryText(locale, "aux.capability.persistent_storage");
        case Capability::ThirdPartyStorage: return AuxiliaryText(locale, "aux.capability.third_party_storage");
        case Capability::Automation: return AuxiliaryText(locale, "aux.capability.automation");
        case Capability::UserScript: return AuxiliaryText(locale, "aux.capability.user_script");
    }
    return AuxiliaryText(locale, "aux.capability.unknown");
}

[[nodiscard]] inline std::string AuxiliaryPermissionPrompt(
    const core::localization::Locale locale, const bool private_mode, const core::PermissionPrompt& prompt) {
    std::string capabilities;
    for (const auto capability : prompt.capabilities) {
        if (!capabilities.empty()) capabilities += ", ";
        capabilities += AuxiliaryCapability(locale, capability);
    }
    const std::array<core::localization::Argument, 2> arguments = {{
        {"origin", prompt.origin}, {"capabilities", capabilities}}};
    return core::localization::Translate(locale,
        private_mode ? "aux.permission.private_prompt" : "aux.permission.prompt", arguments);
}

}  // namespace openbrowser::desktop
