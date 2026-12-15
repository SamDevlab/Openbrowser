#pragma once

#include <optional>
#include <string>

namespace openbrowser::core {

using WorkspaceId = std::string;

// IDs also name storage partitions, so accept only a single safe path component.
[[nodiscard]] inline bool IsValidWorkspaceId(const WorkspaceId& id) noexcept {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    }
    if (id == "con" || id == "prn" || id == "aux" || id == "nul") return false;
    if (id.size() == 4 && id[3] >= '1' && id[3] <= '9' &&
        (id.compare(0, 3, "com") == 0 || id.compare(0, 3, "lpt") == 0)) return false;
    return true;
}

struct Workspace {
    WorkspaceId id;
    std::string name;
    std::string badge_color{"#3B82F6"};
    bool is_ephemeral{false};
    // Short browser-owned glyph used by Aura's compact workspace rail. Keep it
    // textual so visual identity stays portable and does not require assets.
    std::string icon{"◇"};
    // An inherited pack uses the global Aura preferences.
    std::string aura_theme_pack{"inherit"};
};

}  // namespace openbrowser::core
