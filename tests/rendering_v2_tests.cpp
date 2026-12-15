#include "experimental_renderer/rendering_v2.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace openbrowser::experimental_renderer;

void Require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

AssetBytes Read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    Require(static_cast<bool>(input), "local fixture opens");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

Color Pixel(const RenderResult& result, int x, int y) {
    return result.pixels.at(static_cast<std::size_t>(y * result.width + x));
}

void BoxesAndClipping() {
    const auto result = RenderHtml(
        "<div style='width:40px;height:20px;margin:3px;padding:2px;"
        "border:1px solid #123456;background:#abcdef'></div>", 80, 40);
    Require(ValidateDisplayList(result), "generated display list valid");
    auto invalid = result;
    invalid.display_list.front().bounds.width = -1;
    Require(!ValidateDisplayList(invalid), "invalid display list rejected");
    Require(Pixel(result, 2, 3) == Color{255,255,255}, "margin stays clear");
    Require(Pixel(result, 3, 3) == Color{0x12,0x34,0x56}, "border paints box edge");
    Require(Pixel(result, 4, 4) == Color{0xab,0xcd,0xef}, "background paints inside border");
    Require(Pixel(result, 48, 28) == Color{0x12,0x34,0x56}, "box size includes padding and border");
    Require(Pixel(result, 49, 29) == Color{255,255,255}, "box ends at expected edge");

    const auto clipped = RenderHtml(
        "<div style='width:20px;height:10px;overflow:hidden'>"
        "<div style='width:40px;height:30px;background:red'></div></div>", 50, 35);
    Require(Pixel(clipped, 19, 9) != Color{255,255,255}, "overflow visible within clip");
    Require(Pixel(clipped, 20, 9) == Color{255,255,255}, "horizontal clip applied");
    Require(Pixel(clipped, 0, 10) == Color{255,255,255}, "vertical clip applied");
    const auto visible = RenderHtml(
        "<div style='width:20px;height:10px'>"
        "<div style='width:40px;height:30px;background:red'></div></div>", 50, 35);
    Require(Pixel(visible, 30, 20) != Color{255,255,255}, "visible overflow extends beyond parent");

    const auto wrapped = RenderHtml("<div style='width:20px'>one   two<br>three</div>", 60, 80);
    std::vector<int> ys;
    for (const auto& item : wrapped.display_list)
        if (item.kind == DisplayItem::Kind::Text) ys.push_back(item.bounds.y);
    Require(ys.size() >= 3 && ys.front() < ys.back(), "whitespace and line breaks create lines");
    bool rejected = false;
    try { (void)RenderHtml("x", 4097, 1); } catch (const std::invalid_argument&) { rejected = true; }
    Require(rejected, "oversized viewport rejected");
}

void Flex() {
    const auto boxes = LayoutFlexRow({10, 4, 100, 20}, {20, 20, 10}, {1, 2, 0}, 5);
    Require(boxes.size() == 3, "flex produces one box per child");
    Require(boxes[0].x == 10 && boxes[0].width == 34 &&
            boxes[1].x == 49 && boxes[1].width == 46 &&
            boxes[2].x == 100 && boxes[2].width == 10, "weighted grow and gap");
    const auto narrow = LayoutFlexRow({0, 0, 3, 1}, {20, 20, 20}, {1, 1, 1}, 100);
    Require(narrow.size() == 3 && narrow.back().x + narrow.back().width <= 3, "narrow row stays bounded");
    const auto rendered = RenderHtml(
        "<div style='display:flex;width:100px;gap:4px'>"
        "<div style='width:20px;height:10px;flex-grow:1;background:red'></div>"
        "<div style='width:20px;height:10px;flex-grow:1;background:blue'></div></div>", 110, 20);
    Require(Pixel(rendered, 0, 0) != Color{255,255,255} &&
            Pixel(rendered, 48, 0) == Color{255,255,255} &&
            Pixel(rendered, 52, 0) != Color{255,255,255}, "flex fixture places children and gap");
}

void Assets() {
    const auto root = std::filesystem::path{OPENBROWSER_SOURCE_DIR} / "tests/experimental_renderer/fixtures";
    const auto png = Read(root / "colors.png");
    const auto jpeg = Read(root / "colors.jpg");
    Require(DecodeImage({1,2,3}).pixels.empty(), "invalid image rejected");
    Require(DecodeImage(AssetBytes(16 * 1024 * 1024 + 1)).pixels.empty(), "encoded size limit");
    if (HasPngDecoder()) {
        const auto decoded = DecodeImage(png);
        Require(decoded.width == 2 && decoded.height == 2 && decoded.pixels.size() == 4, "PNG decoded");
        Require(decoded.pixels[0] == Color{255,0,0} && decoded.pixels[3] == Color{255,255,255},
                "PNG color and alpha composited");
        RenderOptions options;
        options.images.emplace("colors.png", png);
        const auto first = RenderDocument("<img src='colors.png' width='4' height='4'>", 6, 6, options);
        const auto second = RenderDocument("<img src='colors.png' width='4' height='4'>", 6, 6, options);
        Require(first.pixels == second.pixels, "image output deterministic");
        Require(Pixel(first, 0, 0) == Color{255,0,0} && Pixel(first, 3, 3) == Color{255,255,255},
                "local image scales and paints");
    } else Require(DecodeImage(png).pixels.empty(), "PNG unavailable reports empty");
    if (HasJpegDecoder()) {
        const auto decoded = DecodeImage(jpeg);
        Require(decoded.width == 2 && decoded.height == 2 && decoded.pixels.size() == 4, "JPEG decoded");
        Require(DecodeImage({0xff, 0xd8, 0x00}).pixels.empty(), "truncated JPEG rejected");
    } else Require(DecodeImage(jpeg).pixels.empty(), "JPEG unavailable reports empty");
    const auto absent = RenderHtml("<img src='https://example.invalid/image.png'>", 10, 10);
    Require(absent.display_list.empty(), "unregistered URL is inert");

    const std::string text = "<div style='font-size:24px'>Ação café Ελληνικά</div>";
    const auto fallback = RenderHtml(text, 300, 80);
    RenderOptions font;
    font.font = Read(root / "fonts/DejaVuSans.ttf");
    const auto shaped = RenderDocument(text, 300, 80, font);
    Require(shaped.pixels == RenderDocument(text, 300, 80, font).pixels, "font output deterministic");
    Require(HasFontShaper() ? shaped.pixels != fallback.pixels : shaped.pixels == fallback.pixels,
            "shaper capability controls font rendering");

    RenderOptions limited;
    limited.font = Read(root / "fonts/OpenbrowserLatinFixture.ttf");
    const auto primary_only = RenderDocument("<div style='font-size:24px'>Ω</div>", 100, 50, limited);
    limited.fallback_fonts = {{0, 1, 2}, font.font};
    const auto with_fallback = RenderDocument("<div style='font-size:24px'>Ω</div>", 100, 50, limited);
    const auto reference = RenderDocument("<div style='font-size:24px'>Ω</div>", 100, 50, font);
    if (HasFontShaper()) {
        Require(with_fallback.pixels != primary_only.pixels, "missing glyph uses supplied fallback");
        Require(with_fallback.pixels == reference.pixels, "fallback uses the reference glyph and metrics");
        Require(with_fallback.pixels == RenderDocument("<div style='font-size:24px'>Ω</div>", 100, 50, limited).pixels,
                "fallback output deterministic");
        const std::string combining = "<div style='font-size:24px'>Á</div>";
        Require(RenderDocument(combining, 100, 50, limited).pixels == RenderDocument(combining, 100, 50, font).pixels,
                "combining sequence selects one covering font");
        const std::string mixed = "<div style='font-size:24px'>AΩA</div>";
        Require(RenderDocument(mixed, 100, 50, limited).pixels == RenderDocument(mixed, 100, 50, limited).pixels,
                "mixed-font output deterministic");
    } else Require(with_fallback.pixels == primary_only.pixels, "portable bitmap ignores local font list");
    limited.fallback_fonts = {{0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}, font.font};
    Require(RenderDocument("<div style='font-size:24px'>Ω</div>", 100, 50, limited).pixels == primary_only.pixels,
            "fallback count is bounded");
}
}  // namespace

int main() {
    try {
        BoxesAndClipping();
        Flex();
        Assets();
        std::cout << "Rendering V2 geometry, pixels and assets passed\n";
    } catch (const std::exception& error) {
        std::cerr << "Rendering V2 failed: " << error.what() << '\n';
        return 1;
    }
}
