# Experimental local renderer

This target is a small independent engineering experiment. It does not replace
or connect to the desktop CEF adapter, and it does not load URLs, scripts,
images, fonts, or other remote content. Its only input is a local HTML file.

The pipeline is intentionally visible and bounded:

1. A small tokenizer/parser builds a parent/child DOM with text and attributes.
2. Embedded `<style>` rules and inline styles support tag, class, ID, compound,
   comma-separated, and descendant selectors. Supported declarations are
   `color`, `background`/`background-color`, `display`, `width`, `height`,
   `margin`, and `padding`; lengths are integer pixels.
3. A top-down block layout creates rectangles and text entries in a display
   list. Text is drawn with a tiny deterministic built-in 5x7 bitmap alphabet.
4. The rasterizer writes a binary PPM image (P6), requiring no image library.

The parser is not an HTML5 parser. It does not implement the full tree builder,
table foster parenting, scripts, external CSS, inline formatting, floats,
flex/grid, borders, font metrics, Unicode glyph shaping, or browser security
behavior. Its CSS cascade is a deliberately small subset for deterministic
fixtures. Treat output as research evidence only, never as general web content
rendering.

## Build and run

From the repository root with CMake 3.24+ and a C++20 compiler:

```powershell
cmake -S . -B build-renderer -DOPENBROWSER_BUILD_TESTS=ON -DOPENBROWSER_BUILD_DESKTOP=OFF
cmake --build build-renderer --config Release --target openbrowser_render_demo openbrowser_experimental_renderer_tests
ctest --test-dir build-renderer -C Release -R openbrowser.experimental_renderer --output-on-failure
.
build-renderer\Release\openbrowser_render_demo.exe tests\experimental_renderer\fixtures\basic.html build-renderer\basic.ppm
```

On single-configuration generators the executable may be at
`build-renderer/openbrowser_render_demo` instead. The PPM is viewable with most
image tools. The regression test checks DOM parsing, a descendant/class CSS
match, hidden content, text display-list output, deterministic pixels, and PPM
serialization.
