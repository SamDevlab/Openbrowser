#include "experimental_renderer/renderer.h"
#include "experimental_renderer/renderer_internal.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size > 16384) return 0;
    using namespace openbrowser::experimental_renderer;
    // Exercise both stylesheet and inline declaration parsing.
    const std::string css(reinterpret_cast<const char*>(data), size);
    std::string attribute;
    for (const char c : css) {
        if (c == '&') attribute += "&amp;";
        else if (c == '"') attribute += "&quot;";
        else if (c == '<') attribute += "&lt;";
        else attribute += c;
    }
    try {
        const auto dom = ParseHtml("<style>" + css + "</style><div class='a' id='x' style=\"" + attribute + "\"><p>text</p></div>");
        static_cast<void>(detail::ComputeStyles(dom));
    } catch (const std::length_error&) {
        // Resource limits are an expected rejection.
    }
    return 0;
}
