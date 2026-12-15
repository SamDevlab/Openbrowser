#pragma once

#include "experimental_renderer/renderer.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace openbrowser::experimental_renderer {

// The caller supplies encoded local assets explicitly. HTML cannot open files
// or network connections. An absent or invalid image is never fetched.
using AssetBytes = std::vector<std::uint8_t>;
using ImageResources = std::unordered_map<std::string, AssetBytes>;
struct RenderOptions {
    ImageResources images;
    AssetBytes font;
    // Ordered, explicitly supplied local fonts. At most four are considered.
    std::vector<AssetBytes> fallback_fonts;
};

struct DecodedImage {
    int width{0};
    int height{0};
    std::vector<Color> pixels;
};

// PNG and JPEG are available when their optional system libraries are built
// in. Unsupported formats and invalid or oversized inputs return an empty image.
[[nodiscard]] DecodedImage DecodeImage(const AssetBytes& bytes);
[[nodiscard]] bool HasPngDecoder() noexcept;
[[nodiscard]] bool HasJpegDecoder() noexcept;
[[nodiscard]] bool HasFontShaper() noexcept;

// Checks buffer dimensions and the structural invariants of a display list.
// Items may extend beyond the viewport because painting applies their clips.
[[nodiscard]] bool ValidateDisplayList(const RenderResult& rendered) noexcept;

// A bounded row layout. Bases and gaps are in pixels. Positive free space
// is allocated in proportion to grow weights with deterministic remainder order.
[[nodiscard]] std::vector<Rect> LayoutFlexRow(
    Rect container, const std::vector<int>& bases, const std::vector<unsigned>& grow, int gap);

[[nodiscard]] RenderResult RenderDocument(
    const std::string& html, int width, int height, const RenderOptions& options);

}  // namespace openbrowser::experimental_renderer
