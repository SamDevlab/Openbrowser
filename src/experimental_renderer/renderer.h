#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

// A bounded local-document renderer experiment. This API is independent of
// Openbrowser's production browser engine adapter.
namespace openbrowser::experimental_renderer {

struct Color {
    std::uint8_t r{255};
    std::uint8_t g{255};
    std::uint8_t b{255};
    friend bool operator==(const Color&, const Color&) = default;
};

enum class NodeKind { Element, Text };

struct Node {
    NodeKind kind{NodeKind::Element};
    std::string name;
    std::string text;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<std::size_t> children;
    std::size_t parent{0};
};

struct Rect { int x{0}; int y{0}; int width{0}; int height{0}; };

struct DisplayItem {
    enum class Kind { FillRect, Text } kind{Kind::FillRect};
    Rect bounds;
    Color color;
    std::string text;
};

struct RenderResult {
    int width{0};
    int height{0};
    std::vector<Node> dom;
    std::vector<DisplayItem> display_list;
    std::vector<Color> pixels;
};

[[nodiscard]] std::vector<Node> ParseHtml(const std::string& html);
[[nodiscard]] RenderResult RenderHtml(const std::string& html, int width, int height);
void WritePpm(const RenderResult& rendered, const std::filesystem::path& path);

}  // namespace openbrowser::experimental_renderer
