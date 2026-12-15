#include "experimental_renderer/rendering_v2.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

#if defined(OPENBROWSER_RENDERER_HAS_PNG)
#include <png.h>
#endif
#if defined(OPENBROWSER_RENDERER_HAS_JPEG)
#include <csetjmp>
extern "C" {
#include <jpeglib.h>
}
#endif

namespace openbrowser::experimental_renderer {
namespace {

constexpr std::size_t kMaxEncoded = 16 * 1024 * 1024;
constexpr std::size_t kMaxPixels = 4 * 1024 * 1024;
bool ValidDimensions(std::size_t w, std::size_t h) {
    return w > 0 && h > 0 && w <= 4096 && h <= 4096 && w <= kMaxPixels / h;
}

#if defined(OPENBROWSER_RENDERER_HAS_PNG)
DecodedImage DecodePng(const AssetBytes& bytes) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, bytes.data(), bytes.size())) return {};
    if (!ValidDimensions(image.width, image.height)) { png_image_free(&image); return {}; }
    image.format = PNG_FORMAT_RGBA;
    std::vector<png_byte> data(PNG_IMAGE_SIZE(image));
    if (!png_image_finish_read(&image, nullptr, data.data(), 0, nullptr)) {
        png_image_free(&image); return {};
    }
    DecodedImage out{static_cast<int>(image.width), static_cast<int>(image.height), {}};
    png_image_free(&image);
    out.pixels.reserve(data.size() / 4);
    for (std::size_t i = 0; i < data.size(); i += 4) {
        const auto composite = [a = data[i + 3]](png_byte c) {
            return static_cast<std::uint8_t>((static_cast<unsigned>(c) * a + 255U * (255U - a) + 127U) / 255U);
        };
        out.pixels.push_back({composite(data[i]), composite(data[i + 1]), composite(data[i + 2])});
    }
    return out;
}
#endif

#if defined(OPENBROWSER_RENDERER_HAS_JPEG)
struct JpegError {
    jpeg_error_mgr manager;
    std::jmp_buf jump;
    unsigned char* data{};
    bool created{false};
};
struct JpegContext { jpeg_decompress_struct decoder{}; JpegError error{}; };

void JpegFailure(j_common_ptr decoder) {
    auto* error = reinterpret_cast<JpegError*>(decoder->err);
    std::longjmp(error->jump, 1);
}
void JpegMessage(j_common_ptr decoder, int level) {
    if (level < 0) JpegFailure(decoder);
}

DecodedImage DecodeJpeg(const AssetBytes& bytes) {
    // libjpeg reports fatal errors through longjmp. Keep all state that must
    // survive the jump in a heap object and release its C allocations there.
    auto context = std::make_unique<JpegContext>();
    auto& decoder = context->decoder;
    auto& error = context->error;
    decoder.err = jpeg_std_error(&error.manager);
    error.manager.error_exit = JpegFailure;
    error.manager.emit_message = JpegMessage;
    if (setjmp(error.jump)) {
        if (error.created) jpeg_destroy_decompress(&decoder);
        std::free(error.data);
        return {};
    }
    jpeg_create_decompress(&decoder);
    error.created = true;
    jpeg_mem_src(&decoder, bytes.data(), static_cast<unsigned long>(bytes.size()));
    if (jpeg_read_header(&decoder, TRUE) != JPEG_HEADER_OK ||
        !ValidDimensions(decoder.image_width, decoder.image_height)) {
        jpeg_destroy_decompress(&decoder); return {};
    }
    decoder.out_color_space = JCS_RGB;
    jpeg_start_decompress(&decoder);
    if (!ValidDimensions(decoder.output_width, decoder.output_height) || decoder.output_components != 3) {
        jpeg_destroy_decompress(&decoder); return {};
    }
    const auto width = decoder.output_width, height = decoder.output_height;
    const auto stride = static_cast<std::size_t>(width) * 3;
    error.data = static_cast<unsigned char*>(std::malloc(stride * height));
    if (!error.data) { jpeg_destroy_decompress(&decoder); return {}; }
    while (decoder.output_scanline < height) {
        JSAMPROW row = error.data + static_cast<std::size_t>(decoder.output_scanline) * stride;
        if (jpeg_read_scanlines(&decoder, &row, 1) != 1) {
            jpeg_destroy_decompress(&decoder); std::free(error.data); return {};
        }
    }
    jpeg_finish_decompress(&decoder);
    jpeg_destroy_decompress(&decoder);
    error.created = false;
    DecodedImage out{static_cast<int>(width), static_cast<int>(height), {}};
    out.pixels.reserve(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i)
        out.pixels.push_back({error.data[3 * i], error.data[3 * i + 1], error.data[3 * i + 2]});
    std::free(error.data);
    return out;
}
#endif

}  // namespace

bool HasPngDecoder() noexcept {
#if defined(OPENBROWSER_RENDERER_HAS_PNG)
    return true;
#else
    return false;
#endif
}
bool HasJpegDecoder() noexcept {
#if defined(OPENBROWSER_RENDERER_HAS_JPEG)
    return true;
#else
    return false;
#endif
}

DecodedImage DecodeImage(const AssetBytes& bytes) {
    if (bytes.empty() || bytes.size() > kMaxEncoded) return {};
#if defined(OPENBROWSER_RENDERER_HAS_PNG)
    if (bytes.size() >= 8 && png_sig_cmp(bytes.data(), 0, 8) == 0) return DecodePng(bytes);
#endif
#if defined(OPENBROWSER_RENDERER_HAS_JPEG)
    if (bytes.size() >= 2 && bytes[0] == 0xff && bytes[1] == 0xd8) return DecodeJpeg(bytes);
#endif
    return {};
}

}  // namespace openbrowser::experimental_renderer

