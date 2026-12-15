#include "experimental_renderer/renderer.h"
#include "experimental_renderer/renderer_internal.h"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace openbrowser::experimental_renderer;
using detail::ComputeStyles;

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool HasError(const ParseResult& result, ParseError error, std::size_t offset) {
    for (const auto& diagnostic : result.diagnostics)
        if (diagnostic.error == error && diagnostic.offset == offset) return true;
    return false;
}
std::size_t ById(const std::vector<Node>& dom, const std::string& id) {
    for (std::size_t i = 0; i < dom.size(); ++i) {
        const auto found = dom[i].attributes.find("id");
        if (found != dom[i].attributes.end() && found->second == id) return i;
    }
    throw std::runtime_error("missing node");
}
void Parser() {
    const std::string html = "<DIV id='a' title='x>y' ID=ignored>Ol\xc3\xa1 &amp;lt; &#x1f642;<br>fim</DIV>";
    const auto parsed = ParseHtmlDetailed(html);
    Require(!parsed.limit_reached && parsed.input_bytes == html.size() &&
        parsed.consumed_bytes == html.size(), "complete parse accounting");
    Require(HasError(parsed, ParseError::DuplicateAttribute, html.find("ID=")), "duplicate attribute offset");
    const auto div = ById(parsed.nodes, "a");
    Require(parsed.nodes[div].source_offset == 0 && parsed.nodes[div].source_end == html.size(), "element source span");
    Require(parsed.nodes[div].attributes.at("title") == "x>y", "quoted angle bracket");
    Require(parsed.nodes[parsed.nodes[div].children[0]].text == "Ol\xc3\xa1 &lt; \xf0\x9f\x99\x82", "single-pass entity decoding");
    Require(parsed.max_depth == 2, "depth accounting includes void elements");
    const auto raw = ParseHtmlDetailed("<style>p::before { content: '<x>&amp;'; }</style><p>one<p>two");
    Require(raw.nodes[2].text == "p::before { content: '<x>&amp;'; }", "style raw text");
    Require(raw.nodes[3].name == "p" && raw.nodes[5].name == "p", "implicit paragraph close");
    const std::string invalid = std::string("<p>") + char(0xc0) + char(0xaf) + "</p>";
    const auto repaired = ParseHtmlDetailed(invalid);
    Require(HasError(repaired, ParseError::InvalidUtf8, 3), "UTF-8 diagnostic offset");
    Require(repaired.nodes[2].text == "\xef\xbf\xbd\xef\xbf\xbd", "invalid UTF-8 replaced");
    const auto malformed = ParseHtmlDetailed("<p>a</wrong><!--");
    Require(HasError(malformed, ParseError::UnexpectedEndTag, 4), "unmatched closing tag");
    Require(HasError(malformed, ParseError::UnterminatedComment, 12), "unterminated comment");
    Require(HasError(malformed, ParseError::UnclosedElement, 0), "unclosed element");
}
void Limits() {
    ParseLimits limits;
    limits.input_bytes = 3;
    Require(ParseHtmlDetailed("abcd", limits).limit_reached, "input bound");
    limits = {};
    limits.depth = 2;
    const auto deep = ParseHtmlDetailed("<a><b><c>z", limits);
    Require(deep.limit_reached && HasError(deep, ParseError::DepthLimit, 6), "depth bound");
    limits = {};
    limits.nodes = 2;
    Require(ParseHtmlDetailed("<a>x</a>", limits).limit_reached, "node bound");
    limits = {};
    limits.attributes_per_element = 1;
    Require(ParseHtmlDetailed("<a x=1 y=2>", limits).limit_reached, "attribute count bound");
    limits = {};
    limits.attribute_bytes = 3;
    Require(ParseHtmlDetailed("<a key=long>", limits).limit_reached, "attribute byte bound");
    limits = {};
    limits.diagnostics = 1;
    limits.depth = 1;
    const auto capped = ParseHtmlDetailed("</x><a><b>", limits);
    Require(capped.diagnostics.size() == 1 && capped.diagnostics[0].error == ParseError::DepthLimit,
        "limit diagnostic retained after diagnostic cap");
    bool rejected = false;
    try { static_cast<void>(ParseHtml(std::string(1024 * 1024 + 1, 'x'))); }
    catch (const std::length_error&) { rejected = true; }
    Require(rejected, "convenience API rejects incomplete parses");
}
void Css() {
    const auto dom = ParseHtml(R"HTML(<html><head><style>
        /* bounded cascade */
        p { color: blue; --tone: green; }
        #target { color: red !important; background: #abc; }
        .a > p[data-kind="x"] { color: black !important; padding: 4px; }
        .a p:first-child { margin: 2px; }
        .a { --saved: var(--base); --base: green; }
        span { color: var(--saved, blue); }
        @media screen { p { background: red; } }
    </style></head><body><div class="a"><p id="target" data-kind="x" style="color: white">T</p>
    <span id="child" style="--base: red; background: var(--missing, #123456)">S</span></div></body></html>)HTML");
    const auto styles = ComputeStyles(dom);
    const auto target = ById(dom, "target"), child = ById(dom, "child");
    Require(styles[target].text == Color{220, 35, 45}, "important ID outranks inline normal and class");
    Require(styles[target].background == Color{170, 187, 204}, "short hex background");
    Require(detail::Length(styles[target].values, "padding", 0) == 4, "child and attribute selector");
    Require(detail::Length(styles[target].values, "margin", 0) == 2, "first-child selector");
    Require(styles[child].text == Color{30, 150, 70}, "custom property resolved before inheritance");
    Require(styles[child].background == Color{18, 52, 86}, "custom property fallback");
    const auto case_dom = ParseHtml("<style>.Case {color:red} .case {color:blue}</style><p id=x class=Case>x</p>");
    Require(ComputeStyles(case_dom)[ById(case_dom, "x")].text == Color{220, 35, 45}, "class case preserved");
    const auto cycle = ParseHtml("<p id=x style='--a:var(--b);--b:var(--a);color:var(--a,blue)'>x</p>");
    Require(ComputeStyles(cycle)[ById(cycle, "x")].text == Color{40, 90, 220}, "variable cycle fallback");
    const auto invalid = ParseHtml("<p id=x style='color:#zz0000;display:none'>x</p>");
    const auto invalid_styles = ComputeStyles(invalid);
    Require(invalid_styles[ById(invalid, "x")].hidden, "display none");
    Require(invalid_styles[ById(invalid, "x")].text == Color{0, 0, 0}, "invalid hex ignored");
    const auto boxes = ParseHtml("<style>p {padding-left:9px; padding:var(--p); margin:1px 2px 3px 4px; "
        "margin-left:8px !important} </style><p id=x style='--p:2px 5px; margin:6px'>x</p>");
    const auto box = ComputeStyles(boxes)[ById(boxes, "x")].values;
    Require(detail::Length(box, "padding-left", 0) == 5 && detail::Length(box, "padding-top", 0) == 2,
        "resolved shorthand overrides earlier longhand");
    Require(detail::Length(box, "margin-top", 0) == 6 && detail::Length(box, "margin-left", 0) == 8,
        "important longhand overrides inline shorthand");
    auto flex_dom = ParseHtml("<p id=x style='flex-grow:4;flex:2 1 30px;flex-shrink:3 !important'>x</p>");
    const auto flex_index = ById(flex_dom, "x");
    const auto flex = ComputeStyles(flex_dom)[flex_index].values;
    Require(flex.at("flex-grow") == "2" && flex.at("flex-shrink") == "3" && flex.at("flex-basis") == "30px",
        "flex shorthand and longhand precedence");
    flex_dom[flex_index].attributes["style"] = "color:blue;flex:none";
    const auto changed = ComputeStyles(flex_dom)[flex_index];
    Require(changed.text == Color{40, 90, 220} && changed.values.at("flex-grow") == "0", "style recomputation after edit");
    bool bounded = false;
    try {
        static_cast<void>(ComputeStyles(ParseHtml("<style>" + std::string(256 * 1024 + 1, 'x') + "</style>")));
    } catch (const std::length_error&) { bounded = true; }
    Require(bounded, "CSS byte bound");
}
}  // namespace

int main() {
    try { Parser(); Limits(); Css(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    std::cout << "Experimental parser and CSS checks passed\n";
}
