#include "experimental_renderer/paint_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>

#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>
#include <hb.h>
#endif

namespace openbrowser::experimental_renderer::detail {
namespace {

int Right(Rect r) { return r.x + std::max(0, r.width); }
int Bottom(Rect r) { return r.y + std::max(0, r.height); }

void Blend(RenderResult& out, int x, int y, Rect clip, Color color, unsigned alpha) {
    if (x < 0 || y < 0 || x >= out.width || y >= out.height ||
        x < clip.x || y < clip.y || x >= Right(clip) || y >= Bottom(clip)) return;
    auto& pixel = out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)];
    const auto mix = [alpha](std::uint8_t a, std::uint8_t b) {
        return static_cast<std::uint8_t>((static_cast<unsigned>(a) * alpha +
            static_cast<unsigned>(b) * (255U - alpha) + 127U) / 255U);
    };
    pixel = {mix(color.r, pixel.r), mix(color.g, pixel.g), mix(color.b, pixel.b)};
}

std::uint32_t Codepoint(std::string_view s, std::size_t& pos) {
    const auto first = static_cast<unsigned char>(s[pos++]);
    if (first < 0x80) return first;
    unsigned count = 0;
    std::uint32_t value = 0;
    if ((first & 0xe0U) == 0xc0U) { count = 1; value = first & 0x1fU; }
    else if ((first & 0xf0U) == 0xe0U) { count = 2; value = first & 0x0fU; }
    else if ((first & 0xf8U) == 0xf0U) { count = 3; value = first & 0x07U; }
    else return 0xfffd;
    for (unsigned i = 0; i < count; ++i) {
        if (pos >= s.size() || (static_cast<unsigned char>(s[pos]) & 0xc0U) != 0x80U) return 0xfffd;
        value = (value << 6) | (static_cast<unsigned char>(s[pos++]) & 0x3fU);
    }
    return value;
}

// The fallback covers the Latin alphabet and common Portuguese diacritics.
// Accents are drawn above the base glyph. Other scripts use a visible box.
char BaseLetter(std::uint32_t cp, int& accent) {
    accent = 0;
    if (cp >= 'a' && cp <= 'z') return static_cast<char>(cp - 'a' + 'A');
    if (cp < 128) return static_cast<char>(cp);
    switch (cp) {
    case 0x00c1: case 0x00e1: accent = 1; return 'A';
    case 0x00c0: case 0x00e0: accent = 2; return 'A';
    case 0x00c2: case 0x00e2: accent = 3; return 'A';
    case 0x00c3: case 0x00e3: accent = 4; return 'A';
    case 0x00c9: case 0x00e9: accent = 1; return 'E';
    case 0x00ca: case 0x00ea: accent = 3; return 'E';
    case 0x00cd: case 0x00ed: accent = 1; return 'I';
    case 0x00d3: case 0x00f3: accent = 1; return 'O';
    case 0x00d4: case 0x00f4: accent = 3; return 'O';
    case 0x00d5: case 0x00f5: accent = 4; return 'O';
    case 0x00da: case 0x00fa: accent = 1; return 'U';
    case 0x00c7: case 0x00e7: accent = 5; return 'C';
    default: return '?';
    }
}

void BitmapText(RenderResult& out, const DisplayItem& item, Rect clip) {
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

    const int scale = std::max(1, item.font_size / 10);
    int x = item.bounds.x;
    int y = item.bounds.y + scale * 2;
    for (std::size_t pos = 0; pos < item.text.size();) {
        int accent = 0;
        const char ch = BaseLetter(Codepoint(item.text, pos), accent);
        if (ch == ' ') { x += 4 * scale; continue; }
        int glyph = -1;
        if (ch >= 'A' && ch <= 'Z') glyph = ch - 'A';
        else if (ch >= '0' && ch <= '9') glyph = 26 + ch - '0';
        if (glyph >= 0) {
            for (int row = 0; row < 7; ++row) for (int col = 0; col < 5; ++col)
                if ((glyphs[static_cast<std::size_t>(glyph)][static_cast<std::size_t>(row)] & (1U << (4 - col))) != 0)
                    Fill(out, {x + col * scale, y + row * scale, scale, scale}, clip, item.color);
        } else {
            Fill(out, {x, y, 4 * scale, scale}, clip, item.color);
            Fill(out, {x, y + 6 * scale, 4 * scale, scale}, clip, item.color);
        }
        if (accent > 0 && accent < 5) {
            Fill(out, {x + 2 * scale, y - scale, 2 * scale, scale}, clip, item.color);
            if (accent == 3 || accent == 4) Fill(out, {x + scale, y - 2 * scale, 2 * scale, scale}, clip, item.color);
        } else if (accent == 5) Fill(out, {x + 2 * scale, y + 7 * scale, scale, scale}, clip, item.color);
        x += 6 * scale;
    }
}

}  // namespace

Rect Intersect(Rect a, Rect b) noexcept {
    const int x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(Right(a), Right(b)) - x),
                  std::max(0, std::min(Bottom(a), Bottom(b)) - y)};
}

void Fill(RenderResult& out, Rect bounds, Rect clip, Color color) {
    const Rect r = Intersect(Intersect(bounds, clip), {0, 0, out.width, out.height});
    for (int y = r.y; y < r.y + r.height; ++y)
        for (int x = r.x; x < r.x + r.width; ++x)
            out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)] = color;
}

void PaintImage(RenderResult& out, const DecodedImage& image, Rect bounds, Rect clip) {
    if (image.width < 1 || image.height < 1 || bounds.width < 1 || bounds.height < 1) return;
    const Rect r = Intersect(Intersect(bounds, clip), {0, 0, out.width, out.height});
    for (int y = r.y; y < r.y + r.height; ++y) for (int x = r.x; x < r.x + r.width; ++x) {
        const auto sx = static_cast<int>((static_cast<std::int64_t>(x - bounds.x) * image.width) / bounds.width);
        const auto sy = static_cast<int>((static_cast<std::int64_t>(y - bounds.y) * image.height) / bounds.height);
        out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)] =
            image.pixels[static_cast<std::size_t>(sy) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(sx)];
    }
}

struct TextPainter::Impl {
#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
    FT_Library library{};
    FT_Face face{};
    hb_font_t* font{};
    struct Glyph { int left{}, top{}, width{}, height{}; std::vector<unsigned char> alpha; };
    std::unordered_map<std::uint64_t, Glyph> glyphs;
    std::size_t cache_bytes{};

    explicit Impl(const AssetBytes& bytes) {
        if (bytes.empty() || bytes.size() > 16 * 1024 * 1024) return;
        if (FT_Init_FreeType(&library) != 0) return;
        if (FT_New_Memory_Face(library, bytes.data(), static_cast<FT_Long>(bytes.size()), 0, &face) != 0) return;
        font = hb_ft_font_create_referenced(face);
    }
    ~Impl() {
        if (font) hb_font_destroy(font);
        if (face) FT_Done_Face(face);
        if (library) FT_Done_FreeType(library);
    }
    bool Size(int size) {
        if (!font || FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(size)) != 0) return false;
        hb_ft_font_changed(font);
        return true;
    }
    struct Shaped { unsigned glyph; int x_advance, x_offset, y_offset; };
    std::vector<Shaped> Shape(std::string_view text) {
        hb_buffer_t* buffer = hb_buffer_create();
        hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0, static_cast<int>(text.size()));
        hb_buffer_guess_segment_properties(buffer);
        hb_shape(font, buffer, nullptr, 0);
        unsigned count = 0;
        const auto* infos = hb_buffer_get_glyph_infos(buffer, &count);
        const auto* positions = hb_buffer_get_glyph_positions(buffer, &count);
        std::vector<Shaped> result;
        result.reserve(count);
        for (unsigned i = 0; i < count; ++i)
            result.push_back({infos[i].codepoint, positions[i].x_advance, positions[i].x_offset, positions[i].y_offset});
        hb_buffer_destroy(buffer);
        return result;
    }
    Glyph Raster(unsigned id, int size) {
        const auto key = (static_cast<std::uint64_t>(size) << 32) | id;
        const auto found = glyphs.find(key);
        if (found != glyphs.end()) return found->second;
        Glyph glyph;
        if (FT_Load_Glyph(face, id, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0) return glyph;
        const auto& bitmap = face->glyph->bitmap;
        if (bitmap.width > 256 || bitmap.rows > 256 || bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) return glyph;
        glyph.left = face->glyph->bitmap_left; glyph.top = face->glyph->bitmap_top;
        glyph.width = static_cast<int>(bitmap.width); glyph.height = static_cast<int>(bitmap.rows);
        glyph.alpha.resize(static_cast<std::size_t>(glyph.width) * static_cast<std::size_t>(glyph.height));
        for (int row = 0; row < glyph.height; ++row) {
            const int source_row = bitmap.pitch >= 0 ? row : glyph.height - 1 - row;
            const auto* source = bitmap.buffer + source_row * std::abs(bitmap.pitch);
            std::copy_n(source, glyph.width, glyph.alpha.data() + row * glyph.width);
        }
        if (glyphs.size() < 2048 && cache_bytes + glyph.alpha.size() <= 8 * 1024 * 1024) {
            cache_bytes += glyph.alpha.size(); glyphs.emplace(key, glyph);
        }
        return glyph;
    }
#else
    explicit Impl(const AssetBytes&) {}
#endif
};

TextPainter::TextPainter(const AssetBytes& font) : impl_(std::make_unique<Impl>(font)) {}
TextPainter::~TextPainter() = default;

int TextPainter::LineHeight(int size) const noexcept {
#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
    if (impl_->Size(size)) return std::max(size + 2, static_cast<int>((impl_->face->size->metrics.height + 63) / 64));
#endif
    return std::max(1, size / 10) * 10;
}

int TextPainter::Measure(std::string_view text, int size) {
#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
    if (impl_->Size(size)) {
        std::int64_t advance = 0;
        for (const auto& g : impl_->Shape(text)) advance += g.x_advance;
        return static_cast<int>(std::clamp<std::int64_t>((advance + 63) / 64, 0, 10000000));
    }
#endif
    const int scale = std::max(1, size / 10);
    int width = 0;
    for (std::size_t pos = 0; pos < text.size();) {
        const auto cp = Codepoint(text, pos);
        width += (cp == ' ' ? 4 : 6) * scale;
    }
    return width;
}

void TextPainter::Draw(RenderResult& out, const DisplayItem& item, Rect clip) {
#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
    if (impl_->Size(item.font_size)) {
        const int baseline = item.bounds.y + static_cast<int>((impl_->face->size->metrics.ascender + 63) / 64);
        std::int64_t pen = static_cast<std::int64_t>(item.bounds.x) * 64;
        for (const auto& g : impl_->Shape(item.text)) {
            const auto glyph = impl_->Raster(g.glyph, item.font_size);
            const int x = static_cast<int>((pen + g.x_offset) / 64) + glyph.left;
            const int y = baseline - g.y_offset / 64 - glyph.top;
            for (int row = 0; row < glyph.height; ++row) for (int col = 0; col < glyph.width; ++col)
                Blend(out, x + col, y + row, clip, item.color, glyph.alpha[static_cast<std::size_t>(row * glyph.width + col)]);
            pen += g.x_advance;
        }
        return;
    }
#endif
    BitmapText(out, item, clip);
}

}  // namespace openbrowser::experimental_renderer::detail

namespace openbrowser::experimental_renderer {
bool HasFontShaper() noexcept {
#if defined(OPENBROWSER_RENDERER_HAS_SHAPING)
    return true;
#else
    return false;
#endif
}
}  // namespace openbrowser::experimental_renderer

