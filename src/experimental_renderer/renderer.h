#pragma once

#include <cstdint>
#include <filesystem>
#include <cstddef>
#include <optional>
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
    // Byte offsets in the original input, with an exclusive end.
    std::size_t source_offset{0};
    std::size_t source_end{0};
};

struct ParseLimits {
    std::size_t input_bytes{1024 * 1024};
    std::size_t nodes{16384};
    std::size_t depth{128};
    std::size_t attributes_per_element{64};
    std::size_t attribute_bytes{8192};
    std::size_t diagnostics{128};
};

enum class ParseError {
    InputLimit, NodeLimit, DepthLimit, AttributeLimit, InvalidUtf8,
    UnterminatedTag, UnterminatedComment, InvalidTag, DuplicateAttribute,
    UnexpectedEndTag, UnclosedElement
};

struct ParseDiagnostic {
    ParseError error;
    std::size_t offset;
};

struct ParseResult {
    std::vector<Node> nodes;
    std::vector<ParseDiagnostic> diagnostics;
    std::size_t input_bytes{0};
    std::size_t consumed_bytes{0};
    std::size_t max_depth{0};
    bool limit_reached{false};
};

struct Rect { int x{0}; int y{0}; int width{0}; int height{0}; };

struct DisplayItem {
    enum class Kind { FillRect, Text, Image } kind{Kind::FillRect};
    Rect bounds;
    Color color;
    std::string text;
    std::optional<Rect> clip;
    int font_size{14};
};

struct RenderResult {
    int width{0};
    int height{0};
    std::vector<Node> dom;
    std::vector<DisplayItem> display_list;
    std::vector<Color> pixels;
};

[[nodiscard]] std::vector<Node> ParseHtml(const std::string& html);
[[nodiscard]] ParseResult ParseHtmlDetailed(const std::string& html, const ParseLimits& limits = {});
[[nodiscard]] RenderResult RenderHtml(const std::string& html, int width, int height);
void WritePpm(const RenderResult& rendered, const std::filesystem::path& path);

}  // namespace openbrowser::experimental_renderer
