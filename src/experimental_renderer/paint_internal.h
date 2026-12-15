#pragma once

#include "experimental_renderer/rendering_v2.h"

#include <memory>
#include <string_view>

namespace openbrowser::experimental_renderer::detail {

[[nodiscard]] Rect Intersect(Rect a, Rect b) noexcept;
void Fill(RenderResult& output, Rect bounds, Rect clip, Color color);

// Explicit local fonts only. When shaping or all fonts are unavailable, the
// deterministic built-in bitmap font is used.
class TextPainter {
public:
    explicit TextPainter(const AssetBytes& font, const std::vector<AssetBytes>& fallback_fonts);
    ~TextPainter();
    TextPainter(const TextPainter&) = delete;
    TextPainter& operator=(const TextPainter&) = delete;
    [[nodiscard]] int Measure(std::string_view text, int size);
    [[nodiscard]] int LineHeight(int size) const noexcept;
    void Draw(RenderResult& output, const DisplayItem& item, Rect clip);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

void PaintImage(RenderResult& output, const DecodedImage& image, Rect bounds, Rect clip);

}  // namespace openbrowser::experimental_renderer::detail
