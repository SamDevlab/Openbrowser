# Rendering architecture

The distributed desktop browser renders web content through the CEF/Chromium adapter. The Openbrowser core owns browser state and communicates through the engine port. The separate experimental renderer accepts local HTML fixtures and is not the desktop engine.

## Desktop boundary

The adapter under `apps/desktop/` hosts CEF browser views and translates callbacks into Openbrowser events. Logical tab IDs belong to the core. See [architecture](architecture.md) and [engine development](engine-development.md) for ownership and event rules.

## Experimental renderer

The local prototype under `src/experimental_renderer/` parses HTML, computes a limited CSS subset, lays out blocks and emits a display list for a deterministic PPM rasterizer. Its supported subset and component review are described in [the renderer guide](experimental-renderer.md). It does not execute page scripts or load remote resources.

Build the isolated demo and tests using the commands in that guide. When extending the renderer, add a local fixture and check geometry or pixels. Keep renderer experiments separate from the production CEF adapter until their contracts and security boundaries have been qualified.
