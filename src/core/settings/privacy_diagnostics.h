#pragma once

#include "core/settings/settings.h"

#include <cstddef>
#include <string>

namespace openbrowser::core {

// Deliberately accepts counts and settings only. No URLs, names, paths, titles,
// headers or request bodies can enter this diagnostic format.
[[nodiscard]] inline std::string BuildPrivacyDiagnostic(const BrowserSettings& settings,
                                                        std::size_t workspace_count,
                                                        std::size_t history_count,
                                                        std::size_t site_rule_count) {
    const auto days = settings.history_retention_days;
    const auto safe_days = days == 7 || days == 30 || days == 90 || days == 365 ? days : 0;
    return "{\n  \"schema_version\": 1,\n  \"history_recording_enabled\": " +
        std::string(settings.history_recording_enabled ? "true" : "false") +
        ",\n  \"history_retention_days\": " + std::to_string(safe_days) +
        ",\n  \"workspace_count\": " + std::to_string(workspace_count) +
        ",\n  \"history_entry_count\": " + std::to_string(history_count) +
        ",\n  \"active_workspace_site_count\": " + std::to_string(site_rule_count) + "\n}\n";
}

}  // namespace openbrowser::core
