#include "experimental_renderer/renderer.h"
#include "experimental_renderer/renderer_internal.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size > 65536) return 0;
    using namespace openbrowser::experimental_renderer;
    ParseLimits limits;
    limits.input_bytes = 65536;
    limits.nodes = 2048;
    limits.depth = 64;
    try {
        const auto parsed = ParseHtmlDetailed(std::string(reinterpret_cast<const char*>(data), size), limits);
        if (!parsed.limit_reached) static_cast<void>(detail::ComputeStyles(parsed.nodes));
    } catch (const std::length_error&) {
        // Resource limits are an expected rejection.
    }
    return 0;
}
