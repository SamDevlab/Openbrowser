# Engine development

Openbrowser owns tab identity, navigation intent, workspace policy and session state. The desktop adapter translates CEF callbacks into engine events. The independent core can be built and tested without CEF.

## Boundaries

- `src/engine/browser_engine.h` defines commands for tab lifecycle and navigation.
- `src/engine/browser_engine_events.h` defines normalized navigation, title and crash events.
- `apps/desktop/cef_browser_engine.cpp` and its companion files implement the CEF adapter.
- `tests/fakes/fake_browser_engine.h` records commands and can emit events for core tests.

Keep CEF handles and platform UI types in the adapter. A navigation command expresses intent; a committed event supplies the observed result. Preserve Openbrowser tab IDs across the boundary. Document the callback sequence and thread ownership when adding an event.

## Develop and verify

1. Build the engine-independent core with the commands in [the README](../README.md#build-and-test-the-core).
2. Add a fake-engine test for command ordering, failure and late events where relevant.
3. For adapter changes, follow [CEF bootstrap](cef-bootstrap.md) using the exact pinned distribution outside the repository.
4. Run the applicable CEF smoke and compatibility checks in CI. A successful core test alone does not establish desktop behavior.

Changes to engine ownership or policy precedence should include an [architecture decision](adr/0001-engine-boundary.md). Security-sensitive changes should also include negative tests and follow [the security policy](../SECURITY.md).
