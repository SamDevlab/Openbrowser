#include "experimental_renderer/renderer_internal.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

namespace openbrowser::experimental_renderer::detail {

bool IsSpace(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f'; }

namespace {

constexpr std::size_t kCssBytes = 256 * 1024;
constexpr std::size_t kRules = 4096;
constexpr std::size_t kDeclarations = 16384;
constexpr std::size_t kMatchSteps = 4'000'000;
constexpr std::size_t kStyleBytes = 32 * 1024 * 1024;
constexpr std::size_t kValueBytes = 8192;

char LowerChar(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }
std::string Lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = LowerChar(c);
    return out;
}
std::string_view Trim(std::string_view s) {
    while (!s.empty() && IsSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && IsSpace(s.back())) s.remove_suffix(1);
    return s;
}
bool Name(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}
struct Declaration { std::string key; std::string value; bool important; };
struct AttributeSelector { std::string name; std::optional<std::string> value; };
struct Compound {
    std::string tag;
    std::vector<std::string> ids;
    std::vector<std::string> classes;
    std::vector<AttributeSelector> attributes;
    bool root{false};
    bool first_child{false};
    bool last_child{false};
};
using Specificity = std::array<unsigned, 3>;
struct Selector {
    std::vector<Compound> parts;
    // Relation to the preceding compound. A space denotes a descendant.
    std::vector<char> relations;
    Specificity specificity{};
};
struct Rule { Selector selector; std::shared_ptr<const std::vector<Declaration>> declarations; std::size_t order; };

std::string StripComments(std::string_view css) {
    std::string out;
    char quote = 0;
    for (std::size_t i = 0; i < css.size();) {
        const char c = css[i];
        if (quote) {
            out.push_back(c);
            ++i;
            if (c == '\\' && i < css.size()) out.push_back(css[i++]);
            else if (c == quote) quote = 0;
        } else if (c == '\'' || c == '"') { quote = c; out.push_back(c); ++i; }
        else if (c == '/' && i + 1 < css.size() && css[i + 1] == '*') {
            const auto end = css.find("*/", i + 2);
            if (end == std::string_view::npos) break;
            out.push_back(' ');
            i = end + 2;
        } else { out.push_back(c); ++i; }
    }
    return out;
}

// Split at top-level delimiters only. Strings and parentheses can contain
// semicolons, commas and braces without ending a declaration.
std::size_t Delimiter(std::string_view s, std::size_t start, char delimiter) {
    char quote = 0;
    unsigned depth = 0;
    for (std::size_t i = start; i < s.size(); ++i) {
        const char c = s[i];
        if (quote) {
            if (c == '\\' && i + 1 < s.size()) ++i;
            else if (c == quote) quote = 0;
        } else if (c == '\'' || c == '"') quote = c;
        else if (c == '(' || c == '[') ++depth;
        else if ((c == ')' || c == ']') && depth) --depth;
        else if (!depth && c == delimiter) return i;
    }
    return std::string_view::npos;
}

std::size_t BlockEnd(std::string_view css, std::size_t open) {
    char quote = 0;
    unsigned depth = 1;
    for (std::size_t i = open + 1; i < css.size(); ++i) {
        const char c = css[i];
        if (quote) {
            if (c == '\\' && i + 1 < css.size()) ++i;
            else if (c == quote) quote = 0;
        } else if (c == '\'' || c == '"') quote = c;
        else if (c == '{') {
            if (++depth > 64) throw std::length_error("experimental CSS nesting limit reached");
        } else if (c == '}' && --depth == 0) return i;
    }
    return std::string_view::npos;
}

std::vector<Declaration> ParseDeclarations(std::string_view s, std::size_t& count) {
    std::vector<Declaration> out;
    for (std::size_t start = 0; start < s.size();) {
        auto end = Delimiter(s, start, ';');
        if (end == std::string_view::npos) end = s.size();
        const auto part = s.substr(start, end - start);
        const auto colon = Delimiter(part, 0, ':');
        if (colon != std::string_view::npos) {
            const auto raw_key = Trim(part.substr(0, colon));
            const auto raw_value = Trim(part.substr(colon + 1));
            if (!raw_key.empty() && !raw_value.empty() && raw_key.size() <= 128 && raw_value.size() <= kValueBytes) {
                const bool custom = raw_key.starts_with("--");
                auto key = custom ? std::string(raw_key) : Lower(raw_key);
                auto value = std::string(raw_value);
                const auto bang = value.rfind('!');
                bool important = false;
                if (bang != std::string::npos && Lower(Trim(std::string_view(value).substr(bang + 1))) == "important") {
                    important = true;
                    value = std::string(Trim(std::string_view(value).substr(0, bang)));
                }
                if (!value.empty() && ++count > kDeclarations)
                    throw std::length_error("experimental CSS declaration limit reached");
                if (!value.empty()) {
                    if (key == "background") key = "background-color";
                    out.push_back({std::move(key), std::move(value), important});
                }
            }
        }
        if (end == s.size()) break;
        start = end + 1;
    }
    return out;
}

std::optional<Selector> ParseSelector(std::string_view s) {
    s = Trim(s);
    if (s.empty() || s.size() > 256) return std::nullopt;
    Selector out;
    std::size_t i = 0;
    char relation = ' ';
    while (i < s.size()) {
        if (out.parts.size() >= 32) return std::nullopt;
        Compound part;
        bool any = false;
        if (s[i] == '*') { ++i; any = true; }
        else if (Name(s[i])) {
            const auto start = i;
            while (i < s.size() && Name(s[i])) ++i;
            part.tag = Lower(s.substr(start, i - start));
            ++out.specificity[2];
            any = true;
        }
        while (i < s.size() && !IsSpace(s[i]) && s[i] != '>') {
            const char marker = s[i++];
            if (marker == '#' || marker == '.') {
                const auto start = i;
                while (i < s.size() && Name(s[i])) ++i;
                if (i == start) return std::nullopt;
                (marker == '#' ? part.ids : part.classes).emplace_back(s.substr(start, i - start));
                ++out.specificity[marker == '#' ? 0 : 1];
                any = true;
            } else if (marker == '[') {
                while (i < s.size() && IsSpace(s[i])) ++i;
                const auto start = i;
                while (i < s.size() && Name(s[i])) ++i;
                if (i == start) return std::nullopt;
                AttributeSelector attr{Lower(s.substr(start, i - start)), std::nullopt};
                while (i < s.size() && IsSpace(s[i])) ++i;
                if (i < s.size() && s[i] == '=') {
                    ++i;
                    while (i < s.size() && IsSpace(s[i])) ++i;
                    if (i == s.size()) return std::nullopt;
                    if (s[i] == '\'' || s[i] == '"') {
                        const char quote = s[i++];
                        const auto v = i;
                        while (i < s.size() && s[i] != quote) ++i;
                        if (i == s.size()) return std::nullopt;
                        attr.value = std::string(s.substr(v, i - v));
                        ++i;
                    } else {
                        const auto v = i;
                        while (i < s.size() && Name(s[i])) ++i;
                        if (i == v) return std::nullopt;
                        attr.value = std::string(s.substr(v, i - v));
                    }
                    while (i < s.size() && IsSpace(s[i])) ++i;
                }
                if (i == s.size() || s[i++] != ']') return std::nullopt;
                part.attributes.push_back(std::move(attr));
                ++out.specificity[1];
                any = true;
            } else if (marker == ':') {
                const auto start = i;
                while (i < s.size() && Name(s[i])) ++i;
                const auto pseudo = Lower(s.substr(start, i - start));
                if (pseudo == "root") part.root = true;
                else if (pseudo == "first-child") part.first_child = true;
                else if (pseudo == "last-child") part.last_child = true;
                else return std::nullopt;
                ++out.specificity[1];
                any = true;
            } else return std::nullopt;
        }
        if (!any) return std::nullopt;
        out.parts.push_back(std::move(part));
        out.relations.push_back(relation);
        while (i < s.size() && IsSpace(s[i])) ++i;
        if (i == s.size()) break;
        relation = ' ';
        if (s[i] == '>') {
            relation = '>';
            ++i;
            while (i < s.size() && IsSpace(s[i])) ++i;
            if (i == s.size()) return std::nullopt;
        }
    }
    return out;
}

std::vector<Rule> ParseRules(const std::vector<Node>& dom, std::size_t& declarations) {
    std::vector<Rule> rules;
    std::size_t total_bytes = 0;
    for (const auto& node : dom) {
        if (node.kind != NodeKind::Element || node.name != "style") continue;
        std::string css;
        for (const auto child : node.children) {
            if (child >= dom.size()) throw std::invalid_argument("invalid DOM child");
            if (dom[child].kind != NodeKind::Text) continue;
            if (dom[child].text.size() > kCssBytes - total_bytes)
                throw std::length_error("experimental CSS input limit reached");
            total_bytes += dom[child].text.size();
            css += dom[child].text;
        }
        css = StripComments(css);
        for (std::size_t start = 0; start < css.size();) {
            const auto open = Delimiter(css, start, '{');
            if (open == std::string::npos) break;
            // Skip unsupported at-rules including nested blocks.
            const auto header = Trim(std::string_view(css).substr(start, open - start));
            const auto close = BlockEnd(css, open);
            if (close == std::string::npos) break;
            if (!header.empty() && header.front() != '@') {
                auto values = std::make_shared<const std::vector<Declaration>>(
                    ParseDeclarations(std::string_view(css).substr(open + 1, close - open - 1), declarations));
                for (std::size_t p = 0; p < header.size();) {
                    auto comma = Delimiter(header, p, ',');
                    if (comma == std::string_view::npos) comma = header.size();
                    if (auto selector = ParseSelector(header.substr(p, comma - p))) {
                        if (rules.size() >= kRules) throw std::length_error("experimental CSS rule limit reached");
                        rules.push_back({std::move(*selector), values, rules.size()});
                    }
                    if (comma == header.size()) break;
                    p = comma + 1;
                }
            }
            start = close + 1;
        }
    }
    return rules;
}

bool HasClass(const std::string& classes, std::string_view wanted) {
    for (std::size_t i = 0; i < classes.size();) {
        while (i < classes.size() && IsSpace(classes[i])) ++i;
        const auto start = i;
        while (i < classes.size() && !IsSpace(classes[i])) ++i;
        if (std::string_view(classes).substr(start, i - start) == wanted) return true;
    }
    return false;
}

void Step(std::size_t& budget) {
    if (++budget > kMatchSteps) throw std::length_error("experimental CSS matching limit reached");
}

bool MatchCompound(const std::vector<Node>& dom, std::size_t index, const Compound& part, std::size_t& budget) {
    Step(budget);
    const auto& node = dom[index];
    if (node.kind != NodeKind::Element || index == 0 || (!part.tag.empty() && node.name != part.tag)) return false;
    const auto id = node.attributes.find("id");
    for (const auto& wanted : part.ids)
        if (id == node.attributes.end() || id->second != wanted) return false;
    const auto classes = node.attributes.find("class");
    for (const auto& wanted : part.classes)
        if (classes == node.attributes.end() || !HasClass(classes->second, wanted)) return false;
    for (const auto& attr : part.attributes) {
        const auto found = node.attributes.find(attr.name);
        if (found == node.attributes.end() || (attr.value && found->second != *attr.value)) return false;
    }
    if (part.root && node.parent != 0) return false;
    if (part.first_child || part.last_child) {
        const auto& siblings = dom[node.parent].children;
        std::size_t first = 0, last = 0;
        for (auto sibling : siblings) {
            Step(budget);
            if (dom[sibling].kind != NodeKind::Element) continue;
            if (!first) first = sibling;
            last = sibling;
        }
        if ((part.first_child && first != index) || (part.last_child && last != index)) return false;
    }
    return true;
}

bool MatchAt(const std::vector<Node>& dom, std::size_t node, const Selector& selector,
             std::size_t part, std::size_t& budget) {
    if (!MatchCompound(dom, node, selector.parts[part], budget)) return false;
    if (!part) return true;
    auto parent = dom[node].parent;
    if (selector.relations[part] == '>') return parent && MatchAt(dom, parent, selector, part - 1, budget);
    while (parent) {
        if (MatchAt(dom, parent, selector, part - 1, budget)) return true;
        parent = dom[parent].parent;
    }
    return false;
}

std::optional<Color> ParseColor(std::string_view input) {
    const auto value = Lower(Trim(input));
    if (value == "red") return Color{220, 35, 45};
    if (value == "green") return Color{30, 150, 70};
    if (value == "blue") return Color{40, 90, 220};
    if (value == "black") return Color{0, 0, 0};
    if (value == "white") return Color{255, 255, 255};
    if (value == "gray" || value == "grey") return Color{128, 128, 128};
    if (value.empty() || value[0] != '#') return std::nullopt;
    const auto hex = [](char c) -> int {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    };
    if (value.size() != 4 && value.size() != 7) return std::nullopt;
    std::array<std::uint8_t, 3> rgb{};
    for (std::size_t n = 0; n < 3; ++n) {
        const int high = hex(value[value.size() == 4 ? 1 + n : 1 + 2 * n]);
        const int low = value.size() == 4 ? high : hex(value[2 + 2 * n]);
        if (high < 0 || low < 0) return std::nullopt;
        rgb[n] = static_cast<std::uint8_t>(high * 16 + low);
    }
    return Color{rgb[0], rgb[1], rgb[2]};
}

struct Winner {
    std::string value;
    bool important;
    bool inline_style;
    Specificity specificity;
    std::size_t order;
    std::size_t position;
};
using Winners = std::unordered_map<std::string, Winner>;

bool HasPriority(const Winner& a, const Winner& b) {
    return std::tie(a.important, a.inline_style, a.specificity, a.order, a.position) >=
        std::tie(b.important, b.inline_style, b.specificity, b.order, b.position);
}

void Apply(Winners& winners, const std::vector<Declaration>& declarations, bool inline_style,
           Specificity specificity, std::size_t order, std::size_t& work) {
    std::size_t position = 0;
    for (const auto& declaration : declarations) {
        Step(work);
        const Winner next{declaration.value, declaration.important, inline_style, specificity, order, position++};
        const auto found = winners.find(declaration.key);
        if (found == winners.end() || HasPriority(next, found->second))
            winners.insert_or_assign(declaration.key, next);
    }
}

// Split box shorthand after variable substitution so a custom property can
// supply multiple values. Whitespace inside functions remains part of a value.
std::vector<std::string> BoxValues(std::string_view value) {
    std::vector<std::string> parts;
    for (std::size_t i = 0; i < value.size();) {
        while (i < value.size() && IsSpace(value[i])) ++i;
        if (i == value.size()) break;
        const auto start = i;
        unsigned depth = 0;
        while (i < value.size() && (depth || !IsSpace(value[i]))) {
            if (value[i] == '(') ++depth;
            else if (value[i] == ')' && depth) --depth;
            ++i;
        }
        parts.emplace_back(value.substr(start, i - start));
        if (parts.size() > 4) return {};
    }
    return parts;
}

bool Number(std::string_view value) {
    if (value.empty()) return false;
    bool digit = false, dot = false;
    for (char c : value) {
        if (c >= '0' && c <= '9') digit = true;
        else if (c == '.' && !dot) dot = true;
        else return false;
    }
    return digit;
}

std::vector<std::string> FlexValues(std::string_view value) {
    if (value == "none") return {"0", "0", "auto"};
    if (value == "auto") return {"1", "1", "auto"};
    if (value == "initial") return {"0", "1", "auto"};
    const auto parts = BoxValues(value);
    if (parts.empty() || parts.size() > 3) return {};
    if (!Number(parts[0])) return parts.size() == 1 ? std::vector<std::string>{"1", "1", parts[0]} : std::vector<std::string>{};
    if (parts.size() == 1) return {parts[0], "1", "0px"};
    if (Number(parts[1])) return {parts[0], parts[1], parts.size() == 3 ? parts[2] : "0px"};
    if (parts.size() == 2) return {parts[0], "1", parts[1]};
    return {};
}

// Resolve custom property references with a fixed recursion and output bound.
// Cycles and missing values invalidate the declaration unless a fallback exists.
std::optional<std::string> ResolveValue(std::string_view value, const Declarations& values,
                                        std::size_t& work, unsigned depth = 0) {
    Step(work);
    if (depth > 16 || value.size() > kValueBytes) return std::nullopt;
    std::string out;
    for (std::size_t start = 0; start < value.size();) {
        const auto var = value.find("var(", start);
        if (var == std::string_view::npos) { out.append(value.substr(start)); break; }
        if (var - start > kValueBytes - out.size()) return std::nullopt;
        out.append(value.substr(start, var - start));
        std::size_t end = var + 4;
        unsigned nesting = 1;
        for (; end < value.size() && nesting; ++end) {
            if (value[end] == '(') ++nesting;
            else if (value[end] == ')') --nesting;
        }
        if (nesting) return std::nullopt;
        const auto args = value.substr(var + 4, end - var - 5);
        const auto comma = Delimiter(args, 0, ',');
        const auto key = Trim(args.substr(0, comma));
        if (!key.starts_with("--")) return std::nullopt;
        const auto found = values.find(std::string(key));
        std::optional<std::string> replacement;
        if (found != values.end()) replacement = ResolveValue(found->second, values, work, depth + 1);
        if (!replacement && comma != std::string_view::npos)
            replacement = ResolveValue(Trim(args.substr(comma + 1)), values, work, depth + 1);
        if (!replacement || replacement->size() > kValueBytes - out.size()) return std::nullopt;
        out += *replacement;
        start = end;
    }
    if (out.size() > kValueBytes) return std::nullopt;
    return out;
}

}  // namespace

int Length(const Declarations& style, const std::string& name, int fallback) {
    const auto found = style.find(name);
    if (found == style.end()) return fallback;
    const auto value = Trim(found->second);
    int result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr == value.data() ||
        (parsed.ptr != value.data() + value.size() &&
         std::string_view(parsed.ptr, static_cast<std::size_t>(value.data() + value.size() - parsed.ptr)) != "px"))
        return fallback;
    return std::clamp(result, 0, 4096);
}

std::vector<ComputedStyle> ComputeStyles(const std::vector<Node>& dom) {
    std::size_t declaration_count = 0;
    const auto rules = ParseRules(dom, declaration_count);
    std::vector<ComputedStyle> styles(dom.size());
    std::size_t match_steps = 0, value_work = 0;
    std::size_t style_bytes = 0;
    for (std::size_t i = 1; i < dom.size(); ++i) {
        const auto parent = dom[i].parent;
        if (parent >= i) throw std::invalid_argument("invalid DOM parent");
        auto& style = styles[i];
        style.text = styles[parent].text;
        style.hidden = styles[parent].hidden;
        if (dom[i].kind == NodeKind::Element) {
            Winners winners;
            for (const auto& [key, value] : styles[parent].values)
                if (key.starts_with("--")) {
                    Step(value_work);
                    style.values.emplace(key, value);
                }
            for (const auto& rule : rules) {
                Step(match_steps);
                if (MatchAt(dom, i, rule.selector, rule.selector.parts.size() - 1, match_steps))
                    Apply(winners, *rule.declarations, false, rule.selector.specificity, rule.order, value_work);
            }
            const auto inline_style = dom[i].attributes.find("style");
            if (inline_style != dom[i].attributes.end()) {
                if (inline_style->second.size() > kCssBytes)
                    throw std::length_error("experimental inline CSS limit reached");
                const auto cleaned = StripComments(inline_style->second);
                Apply(winners, ParseDeclarations(cleaned, declaration_count), true, {}, rules.size(), value_work);
            }
            for (const auto& [key, winner] : winners) {
                if (!key.starts_with("--")) continue;
                if (Lower(winner.value) == "initial") style.values.erase(key);
                else if (Lower(winner.value) != "inherit" && Lower(winner.value) != "unset") style.values[key] = winner.value;
            }
            // Resolve custom properties before inheritance. Resolve against the
            // original map so iteration order cannot affect the result.
            std::vector<std::pair<std::string, std::optional<std::string>>> resolved;
            for (const auto& [key, value] : style.values) {
                if (key.starts_with("--")) resolved.emplace_back(key, ResolveValue(value, style.values, value_work));
            }
            for (auto& [key, value] : resolved) {
                if (value) style.values[key] = std::move(*value);
                else style.values.erase(key);
            }
            for (const auto& [key, winner] : winners) {
                if (key.starts_with("--")) continue;
                auto value = ResolveValue(winner.value, style.values, value_work);
                if (!value) continue;
                const auto keyword = Lower(*value);
                if (keyword == "inherit") {
                    const auto inherited = styles[parent].values.find(key);
                    if (inherited != styles[parent].values.end()) style.values[key] = inherited->second;
                } else if (keyword == "initial" && key == "color") style.values[key] = "black";
                else if (keyword == "initial" && key == "flex") style.values[key] = "initial";
                else if (keyword != "initial" && keyword != "unset") style.values[key] = *value;
            }
            for (const std::string box : {"margin", "padding"}) {
                const auto shorthand = winners.find(box);
                const auto value = style.values.find(box);
                if (shorthand == winners.end() || value == style.values.end()) continue;
                const auto parts = BoxValues(value->second);
                if (parts.empty()) continue;
                const std::array<std::size_t, 4> indexes{0, parts.size() > 1 ? 1U : 0U,
                    parts.size() > 2 ? 2U : 0U, parts.size() > 3 ? 3U : parts.size() > 1 ? 1U : 0U};
                constexpr std::array<const char*, 4> sides{"-top", "-right", "-bottom", "-left"};
                for (std::size_t side = 0; side < sides.size(); ++side) {
                    const auto key = box + sides[side];
                    const auto explicit_side = winners.find(key);
                    if (explicit_side == winners.end() || HasPriority(shorthand->second, explicit_side->second))
                        style.values[key] = parts[indexes[side]];
                }
            }
            const auto flex = winners.find("flex");
            const auto flex_value = style.values.find("flex");
            if (flex != winners.end() && flex_value != style.values.end()) {
                const auto parts = FlexValues(flex_value->second);
                constexpr std::array<const char*, 3> keys{"flex-grow", "flex-shrink", "flex-basis"};
                if (parts.size() == keys.size()) {
                    for (std::size_t part = 0; part < keys.size(); ++part) {
                        const auto explicit_value = winners.find(keys[part]);
                        if (explicit_value == winners.end() || HasPriority(flex->second, explicit_value->second))
                            style.values[keys[part]] = parts[part];
                    }
                }
            }
        } else {
            // Text inherits the parent's computed color and visibility.
            continue;
        }
        if (const auto it = style.values.find("color"); it != style.values.end())
            if (auto color = ParseColor(it->second)) style.text = *color;
        if (const auto it = style.values.find("background-color"); it != style.values.end())
            style.background = ParseColor(it->second);
        const auto display = style.values.find("display");
        style.hidden = style.hidden || (display != style.values.end() && Lower(display->second) == "none") ||
            dom[i].name == "head" || dom[i].name == "style" || dom[i].name == "script";
        for (const auto& [key, value] : style.values) {
            if (key.size() + value.size() > kStyleBytes - style_bytes)
                throw std::length_error("experimental computed style limit reached");
            style_bytes += key.size() + value.size();
        }
    }
    return styles;
}

}  // namespace openbrowser::experimental_renderer::detail
