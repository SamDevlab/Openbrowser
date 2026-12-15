#include "experimental_renderer/renderer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace openbrowser::experimental_renderer {
namespace {

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool IsSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::string Trim(std::string value) {
    const auto first = std::find_if_not(value.begin(), value.end(), IsSpace);
    const auto last = std::find_if_not(value.rbegin(), value.rend(), IsSpace).base();
    if (first >= last) return {};
    return std::string(first, last);
}

std::string DecodeEntities(std::string value) {
    const std::array<std::pair<std::string_view, std::string_view>, 5> entities{{
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&nbsp;", " "}
    }};
    for (const auto& [entity, replacement] : entities) {
        std::size_t at = 0;
        while ((at = value.find(entity, at)) != std::string::npos) {
            value.replace(at, entity.size(), replacement);
            at += replacement.size();
        }
    }
    return value;
}

bool IsVoid(std::string_view tag) {
    return tag == "area" || tag == "base" || tag == "br" || tag == "col" || tag == "embed" ||
        tag == "hr" || tag == "img" || tag == "input" || tag == "link" || tag == "meta" ||
        tag == "param" || tag == "source" || tag == "track" || tag == "wbr";
}

std::vector<Node> Parse(const std::string& html) {
    std::vector<Node> nodes;
    nodes.push_back(Node{NodeKind::Element, "#document", {}, {}, {}, 0});
    std::vector<std::size_t> stack{0};
    std::size_t pos = 0;
    auto append_text = [&](std::string text) {
        text = DecodeEntities(std::move(text));
        if (text.empty()) return;
        const auto parent = stack.back();
        const auto index = nodes.size();
        nodes.push_back(Node{NodeKind::Text, "#text", std::move(text), {}, {}, parent});
        nodes[parent].children.push_back(index);
    };
    while (pos < html.size()) {
        if (html[pos] != '<') {
            const auto end = html.find('<', pos);
            append_text(html.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
            pos = end == std::string::npos ? html.size() : end;
            continue;
        }
        if (html.compare(pos, 4, "<!--") == 0) {
            const auto end = html.find("-->", pos + 4);
            pos = end == std::string::npos ? html.size() : end + 3;
            continue;
        }
        const auto close = html.find('>', pos + 1);
        if (close == std::string::npos) { append_text(html.substr(pos)); break; }
        std::string token = Trim(html.substr(pos + 1, close - pos - 1));
        pos = close + 1;
        if (token.empty() || token.front() == '!' || token.front() == '?') continue;
        const bool closing = token.front() == '/';
        if (closing) {
            token.erase(token.begin());
            const auto name_end = token.find_first_of(" \t\r\n/");
            const auto name = Lower(token.substr(0, name_end));
            for (std::size_t i = stack.size(); i > 1; --i) {
                if (nodes[stack[i - 1]].name == name) { stack.resize(i - 1); break; }
            }
            continue;
        }
        const bool self_closing = !token.empty() && token.back() == '/';
        if (self_closing) token.pop_back();
        std::size_t cursor = 0;
        while (cursor < token.size() && !IsSpace(token[cursor])) ++cursor;
        const auto name = Lower(token.substr(0, cursor));
        if (name.empty()) continue;
        Node node{NodeKind::Element, name, {}, {}, {}, stack.back()};
        while (cursor < token.size()) {
            while (cursor < token.size() && (IsSpace(token[cursor]) || token[cursor] == '/')) ++cursor;
            if (cursor >= token.size()) break;
            const auto key_start = cursor;
            while (cursor < token.size() && !IsSpace(token[cursor]) && token[cursor] != '=' && token[cursor] != '/') ++cursor;
            auto key = Lower(token.substr(key_start, cursor - key_start));
            while (cursor < token.size() && IsSpace(token[cursor])) ++cursor;
            std::string value;
            if (cursor < token.size() && token[cursor] == '=') {
                ++cursor;
                while (cursor < token.size() && IsSpace(token[cursor])) ++cursor;
                if (cursor < token.size() && (token[cursor] == '\'' || token[cursor] == '"')) {
                    const char quote = token[cursor++];
                    const auto value_start = cursor;
                    while (cursor < token.size() && token[cursor] != quote) ++cursor;
                    value = token.substr(value_start, cursor - value_start);
                    if (cursor < token.size()) ++cursor;
                } else {
                    const auto value_start = cursor;
                    while (cursor < token.size() && !IsSpace(token[cursor])) ++cursor;
                    value = token.substr(value_start, cursor - value_start);
                }
            }
            if (!key.empty()) node.attributes[key] = DecodeEntities(std::move(value));
        }
        const auto parent = stack.back();
        const auto index = nodes.size();
        nodes.push_back(std::move(node));
        nodes[parent].children.push_back(index);
        if (!self_closing && !IsVoid(name)) stack.push_back(index);
    }
    return nodes;
}

using Declarations = std::unordered_map<std::string, std::string>;

Declarations ParseDeclarations(std::string_view source) {
    Declarations out;
    std::size_t start = 0;
    while (start < source.size()) {
        auto end = source.find(';', start);
        if (end == std::string_view::npos) end = source.size();
        const auto part = source.substr(start, end - start);
        const auto colon = part.find(':');
        if (colon != std::string_view::npos) {
            auto key = Lower(Trim(std::string(part.substr(0, colon))));
            auto value = Lower(Trim(std::string(part.substr(colon + 1))));
            if (!key.empty() && !value.empty()) out[key] = value;
        }
        start = end + 1;
    }
    return out;
}

struct Rule { std::string selector; Declarations declarations; int specificity{0}; std::size_t order{0}; };

std::vector<Rule> ParseRules(const std::vector<Node>& dom) {
    std::vector<Rule> rules;
    std::size_t order = 0;
    for (const auto& node : dom) {
        if (node.kind != NodeKind::Element || node.name != "style") continue;
        std::string css;
        for (const auto child : node.children) if (dom[child].kind == NodeKind::Text) css += dom[child].text;
        std::size_t pos = 0;
        while (pos < css.size()) {
            const auto open = css.find('{', pos);
            if (open == std::string::npos) break;
            const auto close = css.find('}', open + 1);
            if (close == std::string::npos) break;
            auto selectors = css.substr(pos, open - pos);
            auto declarations = ParseDeclarations(std::string_view(css).substr(open + 1, close - open - 1));
            std::size_t selector_start = 0;
            while (selector_start < selectors.size()) {
                auto comma = selectors.find(',', selector_start);
                if (comma == std::string::npos) comma = selectors.size();
                auto selector = Trim(selectors.substr(selector_start, comma - selector_start));
                int specificity = 0;
                for (char c : selector) if (c == '#') specificity += 100; else if (c == '.') specificity += 10;
                if (!selector.empty()) rules.push_back(Rule{Lower(selector), declarations, specificity, order++});
                selector_start = comma + 1;
            }
            pos = close + 1;
        }
    }
    return rules;
}

bool MatchCompound(const Node& node, std::string_view compound) {
    if (node.kind != NodeKind::Element || compound.empty()) return false;
    std::size_t pos = 0;
    if (compound[pos] != '.' && compound[pos] != '#' && compound[pos] != '*') {
        auto end = compound.find_first_of(".#*", pos);
        if (end == std::string_view::npos) end = compound.size();
        if (node.name != compound.substr(pos, end - pos)) return false;
        pos = end;
    }
    while (pos < compound.size()) {
        const char marker = compound[pos++];
        const auto end = compound.find_first_of(".#*", pos);
        const auto stop = end == std::string_view::npos ? compound.size() : end;
        const auto value = compound.substr(pos, stop - pos);
        if (marker == '#') {
            const auto it = node.attributes.find("id");
            if (it == node.attributes.end() || it->second != value) return false;
        } else if (marker == '.') {
            const auto it = node.attributes.find("class");
            if (it == node.attributes.end()) return false;
            std::istringstream classes(it->second);
            std::string candidate;
            bool found = false;
            while (classes >> candidate) if (candidate == value) found = true;
            if (!found) return false;
        } else if (marker != '*') return false;
        pos = stop;
    }
    return true;
}

bool Matches(const std::vector<Node>& dom, std::size_t index, const std::string& selector) {
    std::istringstream parts(selector);
    std::vector<std::string> compounds;
    std::string part;
    while (parts >> part) compounds.push_back(part);
    if (compounds.empty() || !MatchCompound(dom[index], compounds.back())) return false;
    std::size_t ancestor = dom[index].parent;
    for (std::size_t part_index = compounds.size() - 1; part_index > 0; --part_index) {
        bool found = false;
        while (ancestor != 0) {
            if (MatchCompound(dom[ancestor], compounds[part_index - 1])) {
                found = true;
                ancestor = dom[ancestor].parent;
                break;
            }
            ancestor = dom[ancestor].parent;
        }
        if (!found) return false;
    }
    return true;
}

std::optional<Color> ParseColor(std::string value) {
    if (value == "red") return Color{220, 35, 45};
    if (value == "green") return Color{30, 150, 70};
    if (value == "blue") return Color{40, 90, 220};
    if (value == "black") return Color{0, 0, 0};
    if (value == "white") return Color{255, 255, 255};
    if (value == "gray" || value == "grey") return Color{128, 128, 128};
    if (value.size() == 4 && value[0] == '#') value = std::string{"#"} + value[1] + value[1] + value[2] + value[2] + value[3] + value[3];
    if (value.size() != 7 || value[0] != '#') return std::nullopt;
    try {
        return Color{static_cast<std::uint8_t>(std::stoi(value.substr(1, 2), nullptr, 16)),
                     static_cast<std::uint8_t>(std::stoi(value.substr(3, 2), nullptr, 16)),
                     static_cast<std::uint8_t>(std::stoi(value.substr(5, 2), nullptr, 16))};
    } catch (...) { return std::nullopt; }
}

int Length(const Declarations& style, const std::string& name, int fallback) {
    const auto it = style.find(name);
    if (it == style.end()) return fallback;
    try {
        std::size_t used = 0;
        const int value = std::stoi(it->second, &used);
        if (used < it->second.size() && it->second.substr(used) != "px") return fallback;
        return std::clamp(value, 0, 4096);
    } catch (...) { return fallback; }
}

struct ComputedStyle {
    Declarations values;
    Color text{0, 0, 0};
    std::optional<Color> background;
    bool hidden{false};
};

std::vector<ComputedStyle> ComputeStyles(const std::vector<Node>& dom) {
    const auto rules = ParseRules(dom);
    std::vector<ComputedStyle> styles(dom.size());
    for (std::size_t i = 1; i < dom.size(); ++i) {
        auto& style = styles[i];
        if (dom[dom[i].parent].kind == NodeKind::Element) style.text = styles[dom[i].parent].text;
        std::vector<const Rule*> matching;
        for (const auto& rule : rules) if (Matches(dom, i, rule.selector)) matching.push_back(&rule);
        std::stable_sort(matching.begin(), matching.end(), [](const Rule* a, const Rule* b) {
            return a->specificity == b->specificity ? a->order < b->order : a->specificity < b->specificity;
        });
        for (const auto* rule : matching) for (const auto& [key, value] : rule->declarations) style.values[key] = value;
        if (dom[i].kind == NodeKind::Element) {
            const auto inline_style = dom[i].attributes.find("style");
            if (inline_style != dom[i].attributes.end()) {
                const auto inline_values = ParseDeclarations(inline_style->second);
                for (const auto& [key, value] : inline_values) style.values[key] = value;
            }
        }
        if (const auto it = style.values.find("color"); it != style.values.end()) {
            if (auto color = ParseColor(it->second)) style.text = *color;
        }
        for (const auto key : {"background", "background-color"}) {
            if (const auto it = style.values.find(key); it != style.values.end()) {
                if (auto color = ParseColor(it->second)) style.background = *color;
            }
        }
        style.hidden = styles[dom[i].parent].hidden || style.values["display"] == "none" ||
            dom[i].name == "head" || dom[i].name == "style" || dom[i].name == "script";
    }
    return styles;
}

void PaintRect(RenderResult& out, Rect rect, Color color) {
    const int x0 = std::clamp(rect.x, 0, out.width);
    const int y0 = std::clamp(rect.y, 0, out.height);
    const int x1 = std::clamp(rect.x + rect.width, 0, out.width);
    const int y1 = std::clamp(rect.y + rect.height, 0, out.height);
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x)
        out.pixels[static_cast<std::size_t>(y * out.width + x)] = color;
}

void PaintText(RenderResult& out, const DisplayItem& item) {
    // Tiny deterministic 5x7 research glyphs: uppercase letters and digits are
    // recognizable; unsupported punctuation uses a stable outlined marker.
    static constexpr std::array<std::array<std::uint8_t, 7>, 36> glyphs{{
        {{14,17,17,31,17,17,17}}, {{30,17,17,30,17,17,30}}, {{14,17,16,16,16,17,14}},
        {{30,17,17,17,17,17,30}}, {{31,16,16,30,16,16,31}}, {{31,16,16,30,16,16,16}},
        {{14,17,16,23,17,17,15}}, {{17,17,17,31,17,17,17}}, {{14,4,4,4,4,4,14}},
        {{7,2,2,2,18,18,12}}, {{17,18,20,24,20,18,17}}, {{16,16,16,16,16,16,31}},
        {{17,27,21,21,17,17,17}}, {{17,25,21,19,17,17,17}}, {{14,17,17,17,17,17,14}},
        {{30,17,17,30,16,16,16}}, {{14,17,17,17,21,18,13}}, {{30,17,17,30,20,18,17}},
        {{15,16,16,14,1,1,30}}, {{31,4,4,4,4,4,4}}, {{17,17,17,17,17,17,14}},
        {{17,17,17,17,17,10,4}}, {{17,17,17,21,21,21,10}}, {{17,17,10,4,10,17,17}},
        {{17,17,10,4,4,4,4}}, {{31,1,2,4,8,16,31}},
        {{14,17,19,21,25,17,14}}, {{4,12,4,4,4,4,14}}, {{14,17,1,2,4,8,31}},
        {{30,1,1,14,1,1,30}}, {{2,6,10,18,31,2,2}}, {{31,16,16,30,1,1,30}},
        {{14,16,16,30,17,17,14}}, {{31,1,2,4,8,8,8}}, {{14,17,17,14,17,17,14}},
        {{14,17,17,15,1,1,14}}
    }};
    int x = item.bounds.x;
    int y = item.bounds.y;
    for (char source : item.text) {
        const auto raw = static_cast<unsigned char>(source);
        if (raw == '\n') { x = item.bounds.x; y += 9; continue; }
        if (raw == ' ') { x += 4; continue; }
        const char ch = static_cast<char>(std::toupper(raw));
        int glyph = -1;
        if (ch >= 'A' && ch <= 'Z') glyph = ch - 'A';
        else if (ch >= '0' && ch <= '9') glyph = 26 + ch - '0';
        if (glyph >= 0) {
            for (int row = 0; row < 7; ++row) for (int col = 0; col < 5; ++col)
                if ((glyphs[static_cast<std::size_t>(glyph)][static_cast<std::size_t>(row)] & (1U << (4 - col))) != 0)
                    PaintRect(out, Rect{x + col, y + row, 1, 1}, item.color);
        } else {
            PaintRect(out, Rect{x, y, 3, 1}, item.color);
            PaintRect(out, Rect{x, y + 6, 3, 1}, item.color);
        }
        x += 6;
        if (x + 5 > item.bounds.x + item.bounds.width) { x = item.bounds.x; y += 9; }
    }
}

}  // namespace

std::vector<Node> ParseHtml(const std::string& html) { return Parse(html); }

RenderResult RenderHtml(const std::string& html, int width, int height) {
    if (width < 1 || height < 1 || width > 4096 || height > 4096) throw std::invalid_argument("viewport must be between 1 and 4096 pixels");
    RenderResult out;
    out.width = width;
    out.height = height;
    out.dom = Parse(html);
    out.pixels.assign(static_cast<std::size_t>(width * height), Color{255, 255, 255});
    const auto styles = ComputeStyles(out.dom);
    std::function<int(std::size_t, int, int, int, Color)> layout;
    layout = [&](std::size_t index, int x, int y, int available, Color inherited) -> int {
        const auto& node = out.dom[index];
        const auto& style = styles[index];
        if (style.hidden) return 0;
        if (node.kind == NodeKind::Text) {
            std::string text = node.text;
            std::replace(text.begin(), text.end(), '\t', ' ');
            const int chars_per_line = std::max(1, available / 6);
            int line_count = 1;
            int current = 0;
            for (char& ch : text) {
                if (ch == '\r') ch = ' ';
                if (ch == '\n') { current = 0; ++line_count; continue; }
                if (++current > chars_per_line) { current = 1; ++line_count; }
            }
            while (!text.empty() && IsSpace(text.back())) text.pop_back();
            if (text.empty()) return 0;
            const int text_height = line_count * 9;
            out.display_list.push_back(DisplayItem{DisplayItem::Kind::Text, Rect{x, y, available, text_height}, inherited, std::move(text)});
            return text_height;
        }
        if (node.name == "br") return 9;
        const int margin = Length(style.values, "margin", 0);
        const int padding = Length(style.values, "padding", 0);
        const int left = x + margin + padding;
        const int content_width = std::max(1, std::min(available - 2 * (margin + padding), Length(style.values, "width", available - 2 * (margin + padding))));
        int child_y = y + margin + padding;
        const std::optional<std::size_t> background_slot = style.background
            ? std::optional<std::size_t>{out.display_list.size()} : std::nullopt;
        if (background_slot) out.display_list.push_back(DisplayItem{});
        for (const auto child : node.children) child_y += layout(child, left, child_y, content_width, style.text);
        int content_height = std::max(0, child_y - (y + margin + padding));
        content_height = Length(style.values, "height", content_height);
        const int total_height = margin * 2 + padding * 2 + content_height;
        const int total_width = std::min(available, content_width + margin * 2 + padding * 2);
        if (background_slot) {
            const Rect box{x + margin, y + margin, total_width - margin * 2, total_height - margin * 2};
            out.display_list[*background_slot] = DisplayItem{DisplayItem::Kind::FillRect, box, *style.background, {}};
        }
        return std::max(1, total_height);
    };
    // A document-level background is white; each block paints its background
    // before descendants by stable insertion at the start of that subtree.
    const auto& root = out.dom.front();
    int y = 0;
    for (const auto child : root.children) y += layout(child, 0, y, width, Color{0, 0, 0});
    for (const auto& item : out.display_list) {
        if (item.kind == DisplayItem::Kind::FillRect) PaintRect(out, item.bounds, item.color);
        else PaintText(out, item);
    }
    return out;
}

void WritePpm(const RenderResult& rendered, const std::filesystem::path& path) {
    if (rendered.width < 1 || rendered.height < 1 || rendered.pixels.size() != static_cast<std::size_t>(rendered.width * rendered.height))
        throw std::invalid_argument("render result has an invalid pixel buffer");
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open output PPM");
    file << "P6\n" << rendered.width << ' ' << rendered.height << "\n255\n";
    for (const auto color : rendered.pixels) {
        const std::array<char, 3> rgb{static_cast<char>(color.r), static_cast<char>(color.g), static_cast<char>(color.b)};
        file.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
    }
    if (!file) throw std::runtime_error("failed while writing output PPM");
}

}  // namespace openbrowser::experimental_renderer
