#include "experimental_renderer/renderer.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace openbrowser::experimental_renderer {
namespace {

bool Space(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f'; }
bool Alpha(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool NameChar(char c) noexcept { return Alpha(c) || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ':'; }
char LowerChar(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

std::string Lower(std::string_view text) {
    std::string result(text);
    for (char& c : result) c = LowerChar(c);
    return result;
}

// Returns the length of a well-formed Unicode scalar, or zero for an invalid
// byte. Reject overlong encodings, surrogate values and values above U+10FFFF.
std::size_t Utf8Length(std::string_view s, std::size_t i) noexcept {
    const auto byte = [&](std::size_t p) { return static_cast<unsigned char>(s[p]); };
    const unsigned char first = byte(i);
    if (first > 0 && first < 0x80) return 1;
    std::size_t count = 0;
    if (first >= 0xc2 && first <= 0xdf) count = 2;
    else if (first >= 0xe0 && first <= 0xef) count = 3;
    else if (first >= 0xf0 && first <= 0xf4) count = 4;
    else return 0;
    if (count > s.size() - i) return 0;
    for (std::size_t n = 1; n < count; ++n) if ((byte(i + n) & 0xc0) != 0x80) return 0;
    if ((first == 0xe0 && byte(i + 1) < 0xa0) ||
        (first == 0xed && byte(i + 1) >= 0xa0) ||
        (first == 0xf0 && byte(i + 1) < 0x90) ||
        (first == 0xf4 && byte(i + 1) >= 0x90)) return 0;
    return count;
}

void AppendScalar(std::string& out, std::uint32_t cp) {
    if (cp == 0 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

std::string Sanitize(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto n = Utf8Length(s, i);
        if (n == 0) { AppendScalar(out, 0xfffd); ++i; }
        else { out.append(s.substr(i, n)); i += n; }
    }
    return out;
}

std::string Decode(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '&') {
            const auto nearby = s.substr(i, 33).find(';');
            const auto end = nearby == std::string_view::npos ? nearby : i + nearby;
            if (end != std::string_view::npos) {
                const auto entity = s.substr(i + 1, end - i - 1);
                std::uint32_t cp = 0;
                bool found = true;
                if (entity == "amp") cp = '&';
                else if (entity == "lt") cp = '<';
                else if (entity == "gt") cp = '>';
                else if (entity == "quot") cp = '"';
                else if (entity == "apos") cp = '\'';
                else if (entity == "nbsp") cp = 0xa0;
                else if (!entity.empty() && entity[0] == '#') {
                    std::size_t p = 1;
                    unsigned base = 10;
                    if (p < entity.size() && (entity[p] == 'x' || entity[p] == 'X')) { base = 16; ++p; }
                    if (p == entity.size()) found = false;
                    for (; p < entity.size() && found; ++p) {
                        char c = LowerChar(entity[p]);
                        unsigned digit = c >= '0' && c <= '9' ? static_cast<unsigned>(c - '0') :
                            c >= 'a' && c <= 'f' ? static_cast<unsigned>(c - 'a' + 10) : 16;
                        if (digit >= base) found = false;
                        else if (cp > (0x110000U - digit) / base) cp = 0x110000;
                        else cp = cp * base + digit;
                    }
                } else found = false;
                if (found) { AppendScalar(out, cp); i = end + 1; continue; }
            }
        }
        const auto n = Utf8Length(s, i);
        if (n == 0) { AppendScalar(out, 0xfffd); ++i; }
        else { out.append(s.substr(i, n)); i += n; }
    }
    return out;
}

bool VoidTag(std::string_view s) {
    return s == "area" || s == "base" || s == "br" || s == "col" || s == "embed" ||
        s == "hr" || s == "img" || s == "input" || s == "link" || s == "meta" ||
        s == "param" || s == "source" || s == "track" || s == "wbr";
}

bool ClosesOnStart(std::string_view previous, std::string_view next) {
    if (previous == "li" && next == "li") return true;
    if ((previous == "dt" || previous == "dd") && (next == "dt" || next == "dd")) return true;
    if (previous == "option" && next == "option") return true;
    if ((previous == "td" || previous == "th") && (next == "td" || next == "th" || next == "tr")) return true;
    if (previous == "tr" && next == "tr") return true;
    return previous == "p" && (next == "p" || next == "div" || next == "section" ||
        next == "ul" || next == "ol" || next == "h1" || next == "h2" || next == "h3");
}

std::size_t RawEnd(std::string_view html, std::size_t pos, std::string_view name) {
    while ((pos = html.find('<', pos)) != std::string_view::npos) {
        if (pos + 2 + name.size() <= html.size() && html[pos + 1] == '/') {
            bool match = true;
            for (std::size_t n = 0; n < name.size(); ++n)
                if (LowerChar(html[pos + 2 + n]) != name[n]) { match = false; break; }
            const auto after = pos + 2 + name.size();
            if (match && after < html.size() && (Space(html[after]) || html[after] == '>')) return pos;
        }
        ++pos;
    }
    return html.size();
}

}  // namespace

ParseResult ParseHtmlDetailed(const std::string& html, const ParseLimits& limits) {
    ParseResult result;
    result.input_bytes = html.size();
    result.nodes.push_back(Node{NodeKind::Element, "#document", {}, {}, {}, 0, 0, 0});
    auto diagnose = [&](ParseError error, std::size_t offset, bool limit = false) {
        if (limit) result.limit_reached = true;
        if (result.diagnostics.size() < limits.diagnostics) result.diagnostics.push_back({error, offset});
        else if (limit && !result.diagnostics.empty()) result.diagnostics.back() = {error, offset};
    };
    if (html.size() > limits.input_bytes) { diagnose(ParseError::InputLimit, 0, true); return result; }
    if (limits.nodes < 1) { diagnose(ParseError::NodeLimit, 0, true); return result; }
    const std::string_view input(html);
    for (std::size_t i = 0; i < input.size();) {
        const auto n = Utf8Length(input, i);
        if (!n) { diagnose(ParseError::InvalidUtf8, i); ++i; }
        else i += n;
    }
    std::vector<std::size_t> stack{0};
    std::size_t pos = 0;
    auto append_text = [&](std::size_t begin, std::size_t end, bool raw = false) {
        if (begin == end) return true;
        if (result.nodes.size() >= limits.nodes) { diagnose(ParseError::NodeLimit, begin, true); return false; }
        auto text = raw ? Sanitize(input.substr(begin, end - begin)) : Decode(input.substr(begin, end - begin));
        const auto parent = stack.back();
        const auto index = result.nodes.size();
        result.nodes.push_back(Node{NodeKind::Text, "#text", std::move(text), {}, {}, parent, begin, end});
        result.nodes[parent].children.push_back(index);
        return true;
    };
    while (pos < input.size() && !result.limit_reached) {
        result.consumed_bytes = pos;
        if (stack.size() > 1) {
            const auto& name = result.nodes[stack.back()].name;
            if (name == "style" || name == "script") {
                const auto end = RawEnd(input, pos, name);
                if (end != pos) {
                    if (!append_text(pos, end, true)) break;
                    pos = end;
                    continue;
                }
            }
        }
        if (input[pos] != '<') {
            const auto found = input.find('<', pos);
            const auto end = found == std::string_view::npos ? input.size() : found;
            if (!append_text(pos, end)) break;
            pos = end;
            continue;
        }
        if (input.substr(pos, 4) == "<!--") {
            const auto end = input.find("-->", pos + 4);
            if (end == std::string_view::npos) {
                diagnose(ParseError::UnterminatedComment, pos);
                pos = input.size();
            } else pos = end + 3;
            continue;
        }
        if (pos + 1 >= input.size() || (!Alpha(input[pos + 1]) && input[pos + 1] != '/' &&
            input[pos + 1] != '!' && input[pos + 1] != '?')) {
            if (!append_text(pos, pos + 1)) break;
            ++pos;
            continue;
        }
        std::size_t close = pos + 1;
        char quote = 0;
        for (; close < input.size(); ++close) {
            const char c = input[close];
            if (quote) { if (c == quote) quote = 0; }
            else if (c == '\'' || c == '"') quote = c;
            else if (c == '>') break;
        }
        if (close == input.size()) {
            diagnose(ParseError::UnterminatedTag, pos);
            if (!append_text(pos, input.size())) break;
            pos = input.size();
            continue;
        }
        const auto tag_start = pos;
        auto cursor = pos + 1;
        if (input[cursor] == '!' || input[cursor] == '?') { pos = close + 1; continue; }
        const bool closing = input[cursor] == '/';
        if (closing) ++cursor;
        const auto name_start = cursor;
        while (cursor < close && NameChar(input[cursor])) ++cursor;
        if (cursor == name_start || !Alpha(input[name_start])) {
            diagnose(ParseError::InvalidTag, tag_start);
            if (!append_text(tag_start, tag_start + 1)) break;
            pos = tag_start + 1;
            continue;
        }
        const auto name = Lower(input.substr(name_start, cursor - name_start));
        if (closing) {
            bool matched = false;
            for (std::size_t i = stack.size(); i > 1; --i) {
                if (result.nodes[stack[i - 1]].name != name) continue;
                for (std::size_t j = stack.size(); j > i; --j) {
                    result.nodes[stack[j - 1]].source_end = tag_start;
                    diagnose(ParseError::UnclosedElement, result.nodes[stack[j - 1]].source_offset);
                }
                result.nodes[stack[i - 1]].source_end = close + 1;
                stack.resize(i - 1);
                matched = true;
                break;
            }
            if (!matched) diagnose(ParseError::UnexpectedEndTag, tag_start);
            pos = close + 1;
            continue;
        }
        while (stack.size() > 1 && ClosesOnStart(result.nodes[stack.back()].name, name)) {
            result.nodes[stack.back()].source_end = tag_start;
            stack.pop_back();
        }
        if (stack.size() > limits.depth) { diagnose(ParseError::DepthLimit, tag_start, true); break; }
        if (result.nodes.size() >= limits.nodes) { diagnose(ParseError::NodeLimit, tag_start, true); break; }
        const auto parent = stack.back();
        Node node{NodeKind::Element, name, {}, {}, {}, parent, tag_start, close + 1};
        std::size_t attr_count = 0;
        bool self_closing = false;
        while (cursor < close) {
            while (cursor < close && Space(input[cursor])) ++cursor;
            if (cursor == close) break;
            if (input[cursor] == '/') { self_closing = true; ++cursor; continue; }
            const auto start = cursor;
            while (cursor < close && !Space(input[cursor]) && input[cursor] != '=' && input[cursor] != '/') ++cursor;
            if (cursor == start) { ++cursor; diagnose(ParseError::InvalidTag, start); continue; }
            const auto key = Lower(Sanitize(input.substr(start, cursor - start)));
            while (cursor < close && Space(input[cursor])) ++cursor;
            std::string value;
            if (cursor < close && input[cursor] == '=') {
                ++cursor;
                while (cursor < close && Space(input[cursor])) ++cursor;
                if (cursor < close && (input[cursor] == '\'' || input[cursor] == '"')) {
                    const char q = input[cursor++];
                    const auto value_start = cursor;
                    while (cursor < close && input[cursor] != q) ++cursor;
                    value = Decode(input.substr(value_start, cursor - value_start));
                    if (cursor < close) ++cursor;
                } else {
                    const auto value_start = cursor;
                    while (cursor < close && !Space(input[cursor])) ++cursor;
                    value = Decode(input.substr(value_start, cursor - value_start));
                }
            }
            ++attr_count;
            if (attr_count > limits.attributes_per_element || cursor - start > limits.attribute_bytes) {
                diagnose(ParseError::AttributeLimit, start, true);
                break;
            }
            if (!node.attributes.emplace(key, std::move(value)).second) diagnose(ParseError::DuplicateAttribute, start);
        }
        if (result.limit_reached) break;
        const auto index = result.nodes.size();
        result.nodes.push_back(std::move(node));
        result.nodes[parent].children.push_back(index);
        result.max_depth = std::max(result.max_depth, stack.size());
        if (!self_closing && !VoidTag(name)) stack.push_back(index);
        pos = close + 1;
    }
    result.consumed_bytes = pos;
    if (!result.limit_reached) {
        for (std::size_t i = 1; i < stack.size(); ++i) {
            result.nodes[stack[i]].source_end = pos;
            diagnose(ParseError::UnclosedElement, result.nodes[stack[i]].source_offset);
        }
    }
    result.nodes.front().source_end = pos;
    return result;
}

std::vector<Node> ParseHtml(const std::string& html) {
    auto result = ParseHtmlDetailed(html);
    if (result.limit_reached) throw std::length_error("experimental HTML parser resource limit reached");
    return std::move(result.nodes);
}

}  // namespace openbrowser::experimental_renderer
