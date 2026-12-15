#include "experimental_renderer/paint_internal.h"
#include "experimental_renderer/renderer_internal.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace openbrowser::experimental_renderer {
namespace {

using detail::ComputedStyle;
using detail::Declarations;

int Pixels(std::string_view value, int fallback = 0) {
    if (value.empty()) return fallback;
    int number = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
    if (parsed.ec != std::errc{} ||
        (parsed.ptr != value.data() + value.size() && std::string_view(parsed.ptr, static_cast<std::size_t>(value.data() + value.size() - parsed.ptr)) != "px"))
        return fallback;
    return std::clamp(number, 0, 4096);
}

std::string Value(const Declarations& values, const char* key) {
    const auto found = values.find(key);
    return found == values.end() ? std::string{} : found->second;
}

struct Edges { int top{}, right{}, bottom{}, left{}; };

Edges EdgeValues(const Declarations& values, const char* property) {
    Edges edges;
    std::istringstream input(Value(values, property));
    std::vector<int> parts;
    for (std::string part; input >> part && parts.size() < 4;) parts.push_back(Pixels(part));
    if (!parts.empty()) {
        edges.top = parts[0];
        edges.right = parts.size() > 1 ? parts[1] : edges.top;
        edges.bottom = parts.size() > 2 ? parts[2] : edges.top;
        edges.left = parts.size() > 3 ? parts[3] : edges.right;
    }
    const std::string prefix = std::string(property) + "-";
    edges.top = detail::Length(values, prefix + "top", edges.top);
    edges.right = detail::Length(values, prefix + "right", edges.right);
    edges.bottom = detail::Length(values, prefix + "bottom", edges.bottom);
    edges.left = detail::Length(values, prefix + "left", edges.left);
    return edges;
}

int BorderWidth(const Declarations& values) {
    const int explicit_width = detail::Length(values, "border-width", -1);
    if (explicit_width >= 0) return std::min(explicit_width, 64);
    std::istringstream input(Value(values, "border"));
    std::string part;
    if (!(input >> part)) return 0;
    return std::min(Pixels(part), 64);
}

Color BorderColor(const Declarations& values, Color fallback) {
    std::string color = Value(values, "border-color");
    if (color.empty()) {
        std::istringstream input(Value(values, "border"));
        for (std::string part; input >> part;) color = part;
    }
    if (color == "black") return {0, 0, 0};
    if (color == "white") return {255, 255, 255};
    if (color == "red") return {220, 35, 45};
    if (color == "blue") return {40, 90, 220};
    if (color == "green") return {30, 150, 70};
    if (color.size() == 7 && color[0] == '#') {
        unsigned rgb = 0;
        const auto parsed = std::from_chars(color.data() + 1, color.data() + color.size(), rgb, 16);
        if (parsed.ec == std::errc{} && parsed.ptr == color.data() + color.size())
            return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb)};
    }
    return fallback;
}

bool Inline(const Node& node, const ComputedStyle& style) {
    const auto display = Value(style.values, "display");
    if (!display.empty()) return display == "inline";
    if (node.kind == NodeKind::Text) return true;
    const auto& name = node.name;
    return name == "span" || name == "a" || name == "b" || name == "strong" ||
           name == "i" || name == "em" || name == "code" || name == "small" ||
           name == "br" || name == "img";
}

std::size_t NextUtf8(std::string_view text, std::size_t pos) {
    ++pos;
    while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0U) == 0x80U) ++pos;
    return pos;
}

class Layout {
public:
    Layout(RenderResult& output, const RenderOptions& options)
        : out_(output), styles_(detail::ComputeStyles(output.dom)), text_(options.font, options.fallback_fonts), resources_(options.images) {}

    void Run() {
        const Rect viewport{0, 0, out_.width, out_.height};
        int y = 0;
        Flow flow{0, 0, out_.width, 0, 0, false};
        for (const auto child : out_.dom.front().children) {
            if (styles_[child].hidden) continue;
            if (Inline(out_.dom[child], styles_[child])) {
                InlineNode(child, flow, viewport, 14);
            } else {
                if (flow.line_height > 0) y = flow.y + flow.line_height;
                y += Block(child, 0, y, out_.width, viewport, 14);
                flow = {0, y, out_.width, 0, 0, false};
            }
        }
    }

    void Paint() {
        const Rect viewport{0, 0, out_.width, out_.height};
        for (const auto& item : out_.display_list) {
            const auto clip = item.clip ? detail::Intersect(viewport, *item.clip) : viewport;
            if (item.kind == DisplayItem::Kind::FillRect) detail::Fill(out_, item.bounds, clip, item.color);
            else if (item.kind == DisplayItem::Kind::Text) text_.Draw(out_, item, clip);
            else if (item.kind == DisplayItem::Kind::Image) {
                const auto found = images_.find(item.text);
                if (found != images_.end()) detail::PaintImage(out_, found->second, item.bounds, clip);
            }
        }
    }

private:
    struct Flow {
        int left, y, width, x, line_height;
        bool space;
    };

    const DecodedImage* Image(const std::string& key) {
        if (const auto cached = images_.find(key); cached != images_.end()) return &cached->second;
        const auto supplied = resources_.find(key);
        if (supplied == resources_.end() || images_.size() >= 64) return nullptr;
        auto decoded = DecodeImage(supplied->second);
        constexpr std::size_t max_pixels = 16 * 1024 * 1024;
        if (decoded.pixels.size() > max_pixels - image_pixels_) decoded = {};
        image_pixels_ += decoded.pixels.size();
        return &images_.emplace(key, std::move(decoded)).first->second;
    }

    int IntrinsicWidth(std::size_t index, int size) {
        const auto& node = out_.dom[index];
        if (styles_[index].hidden) return 0;
        if (node.kind == NodeKind::Text) {
            int width = 0;
            bool space = false;
            for (std::size_t pos = 0; pos < node.text.size();) {
                if (detail::IsSpace(node.text[pos])) { space = true; ++pos; continue; }
                const auto start = pos;
                while (pos < node.text.size() && !detail::IsSpace(node.text[pos]) && pos - start < 256)
                    pos = NextUtf8(node.text, pos);
                width += (space && width > 0 ? text_.Measure(" ", size) : 0) +
                         text_.Measure(std::string_view(node.text).substr(start, pos - start), size);
                if (width >= 4096) return 4096;
                space = false;
            }
            return width;
        }
        if (node.name == "img") {
            const auto src = node.attributes.find("src");
            const auto* image = src == node.attributes.end() ? nullptr : Image(src->second);
            const int fallback = image ? image->width : 0;
            const auto width = node.attributes.find("width");
            return detail::Length(styles_[index].values, "width",
                width == node.attributes.end() ? fallback : Pixels(width->second, fallback));
        }
        int width = 0;
        for (const auto child : node.children) {
            width += IntrinsicWidth(child, size);
            if (width >= 4096) return 4096;
        }
        return width;
    }

    void NewLine(Flow& flow, int size) {
        flow.y += std::max(flow.line_height, text_.LineHeight(size));
        flow.x = 0;
        flow.line_height = 0;
        flow.space = false;
    }

    void Word(std::string_view word, Flow& flow, Rect clip, int size, Color color) {
        if (word.empty()) return;
        // Keep shaping and line breaking work bounded for unbroken input.
        if (word.size() > 256) {
            for (std::size_t start = 0; start < word.size();) {
                std::size_t end = start;
                while (end < word.size()) {
                    const auto next = NextUtf8(word, end);
                    if (next - start > 256 && end > start) break;
                    end = next;
                }
                Word(word.substr(start, end - start), flow, clip, size, color);
                start = end;
            }
            return;
        }
        const int space = flow.space && flow.x > 0 ? text_.Measure(" ", size) : 0;
        int width = text_.Measure(word, size);
        if (flow.x > 0 && flow.x + space + width > flow.width) NewLine(flow, size);
        else flow.x += space;
        flow.space = false;
        // Break an oversized word on code point boundaries.
        std::size_t start = 0;
        while (start < word.size()) {
            std::size_t end = word.size();
            width = text_.Measure(word.substr(start), size);
            if (width > flow.width) {
                end = start;
                int measured = 0;
                while (end < word.size()) {
                    const auto next = NextUtf8(word, end);
                    const int advance = text_.Measure(word.substr(start, next - start), size);
                    if (end > start && advance > flow.width) break;
                    measured = advance;
                    end = next;
                }
                width = measured;
            }
            const int height = text_.LineHeight(size);
            DisplayItem item;
            item.kind = DisplayItem::Kind::Text;
            item.bounds = {flow.left + flow.x, flow.y, width, height};
            item.color = color;
            item.text = std::string(word.substr(start, end - start));
            item.clip = clip;
            item.font_size = size;
            out_.display_list.push_back(std::move(item));
            flow.x += width;
            flow.line_height = std::max(flow.line_height, height);
            start = end;
            if (start < word.size()) NewLine(flow, size);
        }
    }

    void InlineNode(std::size_t index, Flow& flow, Rect clip, int inherited_size) {
        const auto& node = out_.dom[index];
        const auto& style = styles_[index];
        if (style.hidden) return;
        const int size = std::clamp(detail::Length(style.values, "font-size", inherited_size), 8, 72);
        if (node.kind == NodeKind::Text) {
            std::size_t pos = 0;
            while (pos < node.text.size()) {
                if (detail::IsSpace(node.text[pos])) { flow.space = true; ++pos; continue; }
                const auto start = pos;
                while (pos < node.text.size() && !detail::IsSpace(node.text[pos])) ++pos;
                Word(std::string_view(node.text).substr(start, pos - start), flow, clip, size, style.text);
            }
            return;
        }
        if (node.name == "br") { NewLine(flow, size); return; }
        if (node.name == "img") {
            const auto src = node.attributes.find("src");
            const auto* image = src == node.attributes.end() ? nullptr : Image(src->second);
            if (!image || image->pixels.empty()) return;
            int width = detail::Length(style.values, "width", image->width);
            int height = detail::Length(style.values, "height", image->height);
            if (const auto it = node.attributes.find("width"); it != node.attributes.end()) width = Pixels(it->second, width);
            if (const auto it = node.attributes.find("height"); it != node.attributes.end()) height = Pixels(it->second, height);
            width = std::max(1, width); height = std::max(1, height);
            const int space = flow.space && flow.x > 0 ? text_.Measure(" ", size) : 0;
            if (flow.x > 0 && flow.x + space + width > flow.width) NewLine(flow, size);
            else flow.x += space;
            DisplayItem item;
            item.kind = DisplayItem::Kind::Image;
            item.bounds = {flow.left + flow.x, flow.y, width, height};
            item.text = src->second; item.clip = clip;
            out_.display_list.push_back(std::move(item));
            flow.x += width; flow.line_height = std::max(flow.line_height, height); flow.space = false;
            return;
        }
        for (const auto child : node.children) InlineNode(child, flow, clip, size);
    }

    void FillBox(Rect bounds, Rect clip, Color color) {
        if (bounds.width <= 0 || bounds.height <= 0) return;
        DisplayItem item;
        item.kind = DisplayItem::Kind::FillRect;
        item.bounds = bounds; item.color = color; item.clip = clip;
        out_.display_list.push_back(std::move(item));
    }

    int Block(std::size_t index, int x, int y, int available, Rect clip, int inherited_size, int forced_width = -1) {
        const auto& node = out_.dom[index];
        const auto& style = styles_[index];
        if (style.hidden) return 0;
        if (node.kind == NodeKind::Text || node.name == "img") {
            Flow flow{x, y, std::max(1, available), 0, 0, false};
            InlineNode(index, flow, clip, inherited_size);
            return std::max(0, flow.y - y + flow.line_height);
        }
        const auto margin = EdgeValues(style.values, "margin");
        const auto padding = EdgeValues(style.values, "padding");
        const int border = BorderWidth(style.values);
        const int size = std::clamp(detail::Length(style.values, "font-size", inherited_size), 8, 72);
        const int room = std::max(1, available - margin.left - margin.right);
        const int inset = padding.left + padding.right + border * 2;
        int content_width = std::max(1, room - inset);
        if (forced_width >= 0) content_width = std::max(1, forced_width - inset);
        else content_width = detail::Length(style.values, "width", content_width);
        content_width = std::max(1, std::min(content_width, detail::Length(style.values, "max-width", content_width)));
        const int box_x = x + margin.left, box_y = y + margin.top;
        const int content_x = box_x + border + padding.left;
        const int content_y = box_y + border + padding.top;
        const int box_width = content_width + inset;
        const auto slot = out_.display_list.size();
        // Reserve the background and border before descendants.
        if (style.background) FillBox({box_x, box_y, box_width, 1}, clip, *style.background);
        const auto border_slot = out_.display_list.size();
        if (border > 0) for (int i = 0; i < 4; ++i) FillBox({0, 0, 1, 1}, clip, BorderColor(style.values, style.text));

        Rect child_clip = clip;
        const int specified_height = detail::Length(style.values, "height", -1);
        if (Value(style.values, "overflow") == "hidden" && specified_height >= 0)
            child_clip = detail::Intersect(clip, {content_x, content_y, content_width, specified_height});

        int cursor = content_y;
        if (Value(style.values, "display") == "flex") {
            std::vector<std::size_t> children;
            std::vector<int> bases;
            std::vector<unsigned> grow;
            for (const auto child : node.children) {
                if (styles_[child].hidden || (out_.dom[child].kind == NodeKind::Text &&
                    std::all_of(out_.dom[child].text.begin(), out_.dom[child].text.end(), detail::IsSpace))) continue;
                children.push_back(child);
                bases.push_back(detail::Length(styles_[child].values, "flex-basis",
                    detail::Length(styles_[child].values, "width", IntrinsicWidth(child, size))));
                grow.push_back(static_cast<unsigned>(std::clamp(detail::Length(styles_[child].values, "flex-grow", 0), 0, 1000)));
            }
            const int gap = detail::Length(style.values, "gap", 0);
            const auto boxes = LayoutFlexRow({content_x, content_y, content_width, 0}, bases, grow, gap);
            int max_height = 0;
            for (std::size_t i = 0; i < children.size(); ++i)
                if (boxes[i].width > 0)
                    max_height = std::max(max_height, Block(children[i], boxes[i].x, content_y, boxes[i].width, child_clip, size, boxes[i].width));
            cursor += max_height;
        } else {
            Flow flow{content_x, cursor, content_width, 0, 0, false};
            auto flush = [&] {
                if (flow.line_height > 0) cursor = flow.y + flow.line_height;
                flow = {content_x, cursor, content_width, 0, 0, false};
            };
            for (const auto child : node.children) {
                if (styles_[child].hidden) continue;
                if (Inline(out_.dom[child], styles_[child])) {
                    InlineNode(child, flow, child_clip, size);
                    cursor = flow.y;
                } else {
                    flush();
                    cursor += Block(child, content_x, cursor, content_width, child_clip, size);
                    flow = {content_x, cursor, content_width, 0, 0, false};
                }
            }
            flush();
        }
        int content_height = std::max(0, cursor - content_y);
        if (specified_height >= 0) content_height = specified_height;
        content_height = std::max(content_height, detail::Length(style.values, "min-height", 0));
        const int box_height = content_height + padding.top + padding.bottom + border * 2;
        if (style.background) out_.display_list[slot].bounds = {box_x, box_y, box_width, box_height};
        if (border > 0) {
            const auto color = BorderColor(style.values, style.text);
            const std::array<Rect, 4> sides{{{box_x, box_y, box_width, border},
                {box_x, box_y + box_height - border, box_width, border},
                {box_x, box_y + border, border, std::max(0, box_height - 2 * border)},
                {box_x + box_width - border, box_y + border, border, std::max(0, box_height - 2 * border)}}};
            for (std::size_t i = 0; i < sides.size(); ++i) {
                auto& item = out_.display_list[border_slot + i];
                item.bounds = sides[i]; item.color = color;
            }
        }
        return margin.top + box_height + margin.bottom;
    }

    RenderResult& out_;
    std::vector<ComputedStyle> styles_;
    detail::TextPainter text_;
    const ImageResources& resources_;
    std::unordered_map<std::string, DecodedImage> images_;
    std::size_t image_pixels_{};
};

}  // namespace

bool ValidateDisplayList(const RenderResult& rendered) noexcept {
    if (rendered.width < 1 || rendered.height < 1 || rendered.width > 4096 || rendered.height > 4096 ||
        rendered.pixels.size() != static_cast<std::size_t>(rendered.width) * static_cast<std::size_t>(rendered.height))
        return false;
    for (const auto& item : rendered.display_list) {
        if (item.bounds.width < 0 || item.bounds.height < 0 ||
            (item.clip && (item.clip->width < 0 || item.clip->height < 0))) return false;
        if (item.kind == DisplayItem::Kind::Text &&
            (item.text.empty() || item.font_size < 8 || item.font_size > 72)) return false;
        if (item.kind == DisplayItem::Kind::Image && item.text.empty()) return false;
    }
    return true;
}

std::vector<Rect> LayoutFlexRow(Rect container, const std::vector<int>& bases,
                                const std::vector<unsigned>& grow, int gap) {
    std::vector<Rect> result;
    if (bases.empty() || bases.size() != grow.size()) return result;
    const int available = std::clamp(container.width, 0, 4096);
    gap = std::clamp(gap, 0, 4096);
    if (bases.size() > 1) gap = std::min(gap, static_cast<int>(static_cast<std::size_t>(available) / (bases.size() - 1)));
    const auto gaps = std::min<std::int64_t>(available, static_cast<std::int64_t>(gap) * static_cast<std::int64_t>(bases.size() - 1));
    int remaining = available - static_cast<int>(gaps);
    std::vector<int> widths;
    widths.reserve(bases.size());
    for (const int base : bases) {
        const int width = std::clamp(base, 0, remaining);
        widths.push_back(width);
        remaining -= width;
    }
    std::uint64_t weight = 0;
    for (const auto g : grow) weight += std::min(g, 1000U);
    const int free = remaining;
    if (weight > 0) {
        for (std::size_t i = 0; i < widths.size(); ++i) {
            const int share = static_cast<int>((static_cast<std::uint64_t>(free) * std::min(grow[i], 1000U)) / weight);
            widths[i] += share; remaining -= share;
        }
        for (std::size_t i = 0; i < widths.size() && remaining > 0; ++i) {
            if (grow[i] != 0) { ++widths[i]; --remaining; }
        }
    }
    int x = container.x;
    for (const int width : widths) {
        result.push_back({x, container.y, width, container.height});
        x += width + gap;
    }
    return result;
}

RenderResult RenderDocument(const std::string& html, int width, int height, const RenderOptions& options) {
    if (width < 1 || height < 1 || width > 4096 || height > 4096)
        throw std::invalid_argument("viewport must be between 1 and 4096 pixels");
    RenderResult out;
    out.width = width; out.height = height;
    out.dom = ParseHtml(html);
    out.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), Color{255, 255, 255});
    if (!out.dom.empty()) {
        Layout layout(out, options);
        layout.Run();
        if (!ValidateDisplayList(out)) throw std::logic_error("invalid renderer display list");
        layout.Paint();
    }
    return out;
}

RenderResult RenderHtml(const std::string& html, int width, int height) {
    return RenderDocument(html, width, height, {});
}

void WritePpm(const RenderResult& rendered, const std::filesystem::path& path) {
    if (rendered.width < 1 || rendered.height < 1 || rendered.width > 4096 || rendered.height > 4096 ||
        rendered.pixels.size() != static_cast<std::size_t>(rendered.width) * static_cast<std::size_t>(rendered.height))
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

