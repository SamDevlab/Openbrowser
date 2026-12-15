# Roadmap

**English** | [Português (Brasil)](roadmap.pt-BR.md)

This roadmap describes engineering priorities. It does not assign release dates or certify work on an open branch as shipped.

## Release and development

- **Published release** — The v0.3.0 release notes describe the tagged Windows x64 product. Verify downloaded packages using the SHA-256 procedure in the [release process](release-process.md). See the [v0.3.0 notes](release-notes-v0.3.0.md).
- **Main** — The integration branch contains work merged since the release. Build from the desired commit using the [build guide](building.md) and consult [implementation progress](implementation-progress.md) for the historical milestones.
- **Experimental branches** — Work may be incomplete or unmerged. Evaluate it against its own tests and review status before relying on it. Only the tagged artifact represents a published release.

## Engineering priorities

1. **Engine currency and security.** Track stable CEF and Chrome separately, review pin upgrades and validate the desktop and product smoke gates. The [engine monitor](engine-security-monitor.md) explains the policy and current limitations.
2. **Localization.** Maintain English and Brazilian Portuguese documentation and develop the product localization layer with deterministic fallback and accessible strings. The [localization policy](localization.md) records the current status. Translated documentation does not imply translated browser UI.
3. **Browser architecture.** Preserve the engine-independent session, capability and provider boundaries while improving native interaction and accessibility. Consult the [architecture](architecture.md) and relevant [decisions](adr/).
4. **Compatibility and observability.** Continue validating normalized network observations and compatibility testing while keeping developer tools outside browser-domain authority. See [web compatibility](web-compatibility.md) and the [Network Lab guide](developer-network-inspector.md).

Use the issue tracker and reviewed changes for current scope and acceptance criteria. The [implementation history](implementation-progress.md) records prior work and is not a release checklist.
