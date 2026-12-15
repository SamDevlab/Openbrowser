# Local JavaScript experiment

The optional runtime connects the independent renderer to a controlled local
document. It is an experimental library and command-line demonstration. It
does not load network content or integrate with the production browser.

## Build and exercise

~~~sh
cmake -S . -B build-js -DOPENBROWSER_BUILD_JS_EXPERIMENT=ON
cmake --build build-js --config Debug --target openbrowser_experimental_runtime_tests openbrowser_interactive_demo
ctest --test-dir build-js -C Debug -R openbrowser.experimental_runtime --output-on-failure
~~~

Run `openbrowser_interactive_demo tests/fixtures/interactive.html
tests/fixtures/interactive.js update output` from the repository root using the
built executable. It writes `output-before.ppm` and `output-after.ppm`.
The script is explicitly supplied and is never loaded from HTML.

## Runtime choice

The experiment pins QuickJS-NG to an immutable archive and verifies its
SHA-256. Its MIT license and copyright notices are in the upstream
[license](https://github.com/quickjs-ng/quickjs/blob/d7215b0ad3fc2c562e8317fd9bca058fd4863804/LICENSE).
The [embedding API](https://quickjs-ng.github.io/quickjs/developer-guide/intro/)
provides memory limits, stack limits, interrupts and pending jobs. The engine
supports modern ECMAScript, but this project has not run a full Test262 suite.
QuickJS-NG is built only when explicitly enabled.

[JavaScriptCore](https://github.com/WebKit/WebKit/tree/main/Source/JavaScriptCore/API)
offers a C embedding API and WebKit integration, with LGPL and other component
licenses to review. Packaging a consistent build across our target platforms
would require additional work. [SpiderMonkey](https://github.com/mozilla-firefox/firefox/tree/main/js/src)
offers a mature JSAPI and Gecko compatibility, with MPL 2.0 and component
licenses. Its build and rooting contracts require a larger integration effort.
Neither alternative has been benchmarked or integrated here. Memory and
compatibility comparisons need equivalent workloads before a production choice.

## Ownership and boundaries

Each document owns one thread-confined runtime and DOM. Element handles expire
when their ancestor's text is replaced. Node IDs are never reused. Only ID
selection, text content, selected attributes and click listeners are exposed.
The host retains no JavaScript values after calls return. Destruction releases
the context and runtime, including listeners and timers.

Memory, stack, source size, node count, cumulative DOM writes, queued timers,
microtasks and execution time are bounded. Cancellation may be signalled by an
atomic flag that outlives the document. Timers use virtual time, ordered by
deadline and insertion order, and run when the host calls `Drain`. Microtasks
run after each script, click and timer. Promise rejection reporting, full DOM
events, layout invalidation, real-time scheduling and browser APIs remain
unimplemented. Mutations are serialized and rendered again on demand.

No filesystem, network, process, module loader or standard-library bindings
are installed. An in-process runtime and cooperative interrupts do not provide
an OS security boundary. Only controlled local input is supported. Security
review, process isolation and broader conformance testing are required before
handling untrusted documents.
