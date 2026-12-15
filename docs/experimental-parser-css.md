# Experimental HTML and CSS

The independent renderer separates the HTML parser, DOM representation, CSS computation, layout and painting. The parser and CSS code has no CEF, Chromium or network dependency. The experiment accepts local strings only.

## HTML contract

`ParseHtmlDetailed` returns a document root at index zero, parent indices, child indices, byte offsets into the original input, diagnostics and accounting. Node indices remain stable within the returned vector. Callers own the vector and must preserve parent/child consistency if they mutate it. Source offsets describe the original parse and do not update after mutation. Text is decoded once. Invalid UTF-8 bytes become replacement characters and generate bounded diagnostics. The convenience `ParseHtml` throws `std::length_error` when a resource limit prevents a complete parse.

Defaults limit input to 1 MiB, nodes to 16,384, element depth to 128, attributes per element to 64, each attribute to 8 KiB and diagnostics to 128. A limit returns a partial result with `limit_reached` set. `consumed_bytes` identifies the processed prefix. Limits can be lowered or raised by the caller. A limit diagnostic replaces the last retained diagnostic when the diagnostic buffer is full.

The parser handles comments, fragments, quoted and unquoted attributes, void elements, style and script raw text, a small named-entity set and numeric references. It recovers from several unmatched tags and common implicit paragraph, list and table endings. It does not implement the complete HTML tree-building algorithm, the full entity table, foreign-content processing or browser script execution. Comments and declarations are omitted from the DOM.

## CSS contract

Style elements and inline declarations participate in the cascade. Supported selectors include type, universal, ID, class, attribute presence and equality, descendant and child combinators, and `:root`, `:first-child` and `:last-child`. The cascade accounts for specificity, source order, inline styles and `!important`. Text color and custom properties inherit. Custom properties support `var()` fallback and bounded cycle resolution. Margin, padding and common flex shorthands expand after substitution and respect longhand precedence. Layout consumes integer pixel lengths and unitless integers through its bounded length helper.

The supported color subset includes short and long hex and a small set of named colors. Named colors retain the original experiment's palette. Unsupported selectors and at-rules are skipped. This is a partial CSS implementation without media queries, full value validation, relative units, animation or incremental invalidation. Styles are recomputed from the supplied DOM on each render, so edits require another computation. CSS input, rules, declarations, selector matching, variable resolution and computed storage have explicit limits and may throw `std::length_error`.

## Fuzzing and qualification

The standalone project in `tests/experimental_renderer/fuzz` provides separate HTML and CSS targets. Clang builds use libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer. GCC can run a deterministic mutation driver with the same sanitizers. Inputs are capped at 64 KiB for HTML and 16 KiB for CSS. The HTML target also lowers the node and depth limits. Resource-limit rejection is expected.

```sh
cmake -S tests/experimental_renderer/fuzz -B build/fuzz -DCMAKE_CXX_COMPILER=clang++
cmake --build build/fuzz
build/fuzz/fuzz_html tests/experimental_renderer/fuzz/corpus/html -max_len=65536 -runs=10000
build/fuzz/fuzz_css tests/experimental_renderer/fuzz/corpus/css -max_len=16384 -runs=10000

cmake -S tests/experimental_renderer/fuzz -B build/fuzz-smoke -DOPENBROWSER_RENDERER_FUZZ_STANDALONE=ON
cmake --build build/fuzz-smoke
build/fuzz-smoke/fuzz_html tests/experimental_renderer/fuzz/corpus/html/*.html
build/fuzz-smoke/fuzz_css tests/experimental_renderer/fuzz/corpus/css/*.css
```

Preserve any libFuzzer crash artifact as a regression seed and add a focused assertion for the corrected behavior. Reproduce it with the matching target and artifact path. The checked-in corpus contains regression seeds, not known crash artifacts. Run fuzzing in an isolated environment with time and memory limits.

## Dependency experiment

The optional `tests/experimental_renderer/lexbor_probe.cpp` adapts a fixed Lexbor document into the existing node vector. It tests attribute and text conversion and exposes the standards-based tree builder's inserted elements. Lexbor is Apache-2.0, C99 and provides a native C API. It offers a direct integration route for this C++ project and an HTML living-standard parser. A production adapter would still need source-offset handling, allocation and input budgets, namespace decisions and license review. The probe does not populate source spans. No dependency is bundled or selected by the build.

The [html5ever](https://github.com/servo/html5ever) parser provides a standards-oriented Rust implementation under Apache-2.0/MIT licensing. Its tokenizer and tree-building coverage make it a useful comparison. An optional Rust-to-C++ probe is described below. [Lexbor](https://github.com/lexbor/lexbor) offers a direct native C boundary. The existing parser remains the current bounded experiment.

To reproduce the Lexbor probe on a Unix-like host from the repository root, build the pinned release separately and link the probe against its static library.

```sh
git clone --depth 1 --branch v2.7.0 https://github.com/lexbor/lexbor.git /tmp/lexbor-probe
cmake -S /tmp/lexbor-probe -B /tmp/lexbor-build -DLEXBOR_BUILD_SHARED=OFF -DLEXBOR_BUILD_STATIC=ON -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/lexbor-build --parallel 4
c++ -O2 -std=c++20 -Isrc -I/tmp/lexbor-probe/source tests/experimental_renderer/lexbor_probe.cpp src/experimental_renderer/html_parser.cpp /tmp/lexbor-build/liblexbor_static.a -o /tmp/lexbor-adapter-probe
/tmp/lexbor-adapter-probe
/tmp/lexbor-adapter-probe --benchmark
```

The [WSL GCC 13 sample](benchmarks/parser-wsl-gcc13.json) compares parsing and
DOM construction for the same generated lists. Lexbor includes conversion to
the local node representation and implied elements. The native parser also
records source offsets and diagnostics. Seven alternating samples each average
five iterations after a warmup. The workloads are synthetic and host load was
uncontrolled. These timings cannot establish standards coverage or general
performance superiority.

### Optional html5ever adapter

`tests/experimental_renderer/html5ever_probe` builds a standalone Rust static
library. The C++ probe copies element names, text, attributes and child links
into the same `Node` representation as the native parser. Callbacks copy data
before returning and never unwind across the ABI. The probe uses a UTF-8 input
limit of 1 MiB, a traversal depth of 128, 16,384 nodes, 64 attributes per
element and 8 KiB per attribute. These limits apply to conversion after the
Rust parser builds its tree. They do not bound all parser allocations.
Namespaces, template contents, source spans and parse diagnostics are not
converted. This is not a production parser or an untrusted-input boundary.

The lockfile pins html5ever 0.27.0 and markup5ever_rcdom 0.3.0 with registry
checksums. Both declare MIT OR Apache-2.0. Transitive packages include MIT,
Apache-2.0 alternatives and Unicode-3.0 terms. Review the resolved dependency
licenses and notices before distribution. The optional probe is outside CMake
and does not add a Rust dependency to the product.

From the repository root on Linux with Rust 1.85.1 installed through rustup
and a C++20 compiler:

```sh
export CARGO_TARGET_DIR=/tmp/openbrowser-html5ever-target
cargo +1.85.1 build --locked --release --manifest-path tests/experimental_renderer/html5ever_probe/Cargo.toml
c++ -O2 -std=c++20 -Isrc tests/experimental_renderer/html5ever_probe.cpp \
  src/experimental_renderer/html_parser.cpp \
  "$CARGO_TARGET_DIR/release/libopenbrowser_html5ever_probe.a" \
  -ldl -lpthread -lm -o /tmp/openbrowser-html5ever-probe
/tmp/openbrowser-html5ever-probe
/tmp/openbrowser-html5ever-probe --benchmark
```

The smoke fixture checks implied elements, attribute conversion, entity
decoding and malformed paragraph recovery. It also checks invalid UTF-8,
oversized input and excessive depth rejection. The [WSL sample](benchmarks/html5ever-wsl-rust185.json)
uses the same generated lists as the Lexbor probe, with seven alternating
samples of five iterations after warmup. Timings include the Rust parser,
tree traversal, C callbacks and C++ node copies. Native timings include source
spans and diagnostics. Shared host load was uncontrolled and the two parsers
perform different standards work. These measurements cannot establish general
performance or standards coverage.
