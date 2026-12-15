# Independent rendering experiment

This local-only renderer is a separate C++ library. It does not use Chromium, CEF, the production browser adapter, or network services.

## Build and run

Build the `openbrowser_render_demo` target for a PPM image. On Windows, build `openbrowser_render_window` for the desktop demonstration. Press Ctrl+O to open a local HTML file. The window reflows on resize and supports the mouse wheel and Page Up and Page Down. Its header reports the DOM size, display-list size and rendering time.

The window also accepts an HTML path and optional explicit local assets.

```text
openbrowser_render_window.exe tests/experimental_renderer/fixtures/basic.html
openbrowser_render_window.exe tests/experimental_renderer/fixtures/rendering-v2.html --font tests/experimental_renderer/fixtures/fonts/DejaVuSans.ttf --image colors.png tests/experimental_renderer/fixtures/colors.png
openbrowser_render_demo tests/experimental_renderer/fixtures/basic.html output.ppm
```

An image is available only when its HTML `src` exactly matches the supplied key. The renderer receives bytes and never resolves URLs or opens files. The window accepts local fixed-drive paths and limits HTML to 1 MiB and individual assets to 16 MiB. Scrolling is bounded to a 4096-pixel rendered surface.

## Layout and painting

The layout supports nested block boxes, pixel widths and heights, margins, padding, borders, clipped overflow, collapsed whitespace, line breaks and word wrapping. Images can be sized with pixel dimensions. The bounded flex row distributes positive free space using grow weights and a pixel gap. The reference tests check geometry, clipping, image pixels and repeated rendering. Grid, full flex sizing and alignment, margin collapse, inline box decoration, percentage sizing, floats and general CSS conformance remain outside this experiment.

Painting uses a validated display list and a bounded RGB viewport. PNG and JPEG decoding use system libpng and libjpeg when available. Images are limited to 4096 pixels per side and four million pixels each. A document can decode up to 64 supplied images and retain up to sixteen million image pixels. PNG transparency is composited on white. Scaling uses nearest-neighbor sampling. Invalid or missing images are skipped.

## Typography and dependency choices

FreeType rasterizes supplied font bytes and HarfBuzz shapes text runs. The pipeline supports Unicode glyphs, kerning and font metrics when both libraries are available. The deterministic bitmap fallback covers Latin and common Portuguese accents. Shaped pixel output can vary with system library versions.

`RenderOptions::fallback_fonts` accepts up to four ordered local font assets.
The primary font is preferred for each supported cluster, followed by the first
supplied font covering the cluster. Adjacent selections are shaped together.
Invalid fonts are skipped. Each asset is limited to 16 MiB and the total
accepted font data to 32 MiB. Missing coverage uses the first valid font's
missing glyph. The Windows demo accepts repeated `--fallback-font <path>`.
No font discovery, file access from HTML or network fetching is performed.
Common combining marks, variation selectors and joined sequences are grouped
for selection. Full Unicode grapheme segmentation, paragraph-level bidirectional
layout and complete Unicode line breaking remain unsupported.

[FreeType](https://freetype.org/freetype2/docs/) provides glyph rasterization and [HarfBuzz](https://harfbuzz.github.io/) provides shaping. Their separation keeps font handling independent of the desktop platform. Platform font APIs would reduce Windows-specific integration work but would make the Linux test path dependent on a second implementation. [libpng](https://libpng.org/pub/png/libpng.html) and [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) provide mature image decoding APIs. CMake discovers system libraries without downloading dependencies. Set `OPENBROWSER_RENDERER_SYSTEM_CODECS=OFF` for the portable fallback build.

[Taffy](https://github.com/DioxusLabs/taffy) offers Rust implementations of Flexbox and Grid. Adopting it would require a maintained foreign-function boundary, ownership rules for node data and measurement callbacks, and a Rust toolchain in the build. The current C++ row experiment keeps those boundaries small while Grid remains a research item. A future evaluation should compare layout fixtures and build complexity before selecting a dependency.

The bundled DejaVu Sans fixture comes from the system DejaVu fonts distribution. Its license is in `tests/experimental_renderer/fixtures/fonts/LICENSE.txt`. The font SHA-256 is `ae7b7855e115a5966d8b1b3f80f254ccc117ec86f9965e202ee2940453837280`. The small color images were generated for the tests.

`OpenbrowserLatinFixture.ttf` is a renamed DejaVu Sans subset containing space
and U+0041, generated with FontTools 4.63.0. The same font license applies.
It makes missing-glyph selection reproducible without system fonts.

## Verification

Run `ctest --test-dir <build> -R "openbrowser\.(experimental_renderer|rendering_v2)$" --output-on-failure` after building the corresponding targets. The V2 tests exercise optional codecs when present and verify the fallback when they are absent. The native window requires a Windows build and interactive verification.
