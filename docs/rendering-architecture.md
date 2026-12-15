# Rendering architecture

The distributed desktop browser renders web content through the CEF/Chromium adapter. The Openbrowser core owns browser state and communicates through the engine port. The separate experimental renderer accepts local HTML fixtures and is not the desktop engine.

## Desktop boundary

The adapter under `apps/desktop/` hosts CEF browser views and translates callbacks into Openbrowser events. Logical tab IDs belong to the core. See [architecture](architecture.md) and [engine development](engine-development.md) for ownership and event rules.

## Experimental renderer

The local prototype under `src/experimental_renderer/` separates HTML parsing, CSS computation, layout and painting. Its bounded layout supports blocks, inline text and a flex row. Local images and supplied fonts are optional. See the [parser and CSS guide](experimental-parser-css.md) and [rendering guide](experimental-rendering-v2.md) for limits and build instructions.

The [optional JavaScript experiment](experimental-runtime.md) runs explicitly supplied local scripts with a restricted DOM and bounded execution. It has no network or filesystem bindings. The renderer never loads remote resources.

Build the isolated demos and tests using the linked guides. When extending the renderer, add a local fixture and check geometry or pixels. Keep renderer experiments separate from the production CEF adapter until their contracts and security boundaries have been qualified.
