#pragma once

#include "experimental_renderer/renderer.h"

#include <optional>
#include <string_view>

namespace openbrowser::experimental_renderer::detail {

using Declarations = std::unordered_map<std::string, std::string>;

struct ComputedStyle {
    Declarations values;
    Color text{0, 0, 0};
    std::optional<Color> background;
    bool hidden{false};
};

[[nodiscard]] bool IsSpace(char c) noexcept;
[[nodiscard]] int Length(const Declarations& style, const std::string& name, int fallback);
[[nodiscard]] std::vector<ComputedStyle> ComputeStyles(const std::vector<Node>& dom);

}  // namespace openbrowser::experimental_renderer::detail
