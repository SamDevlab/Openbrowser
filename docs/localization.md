# Localization and language policy

This document defines Openbrowser's language policy and records the current localization status. It is the reference for contributors adding user-facing text, documentation or translations.

## Language policy

- **English is the canonical engineering language.** Source code, identifiers, code comments, commit messages, issues, pull requests, ADRs and technical documentation are written in English. When a translated document and its English source disagree, the English source is authoritative.
- **English (en-US) and Brazilian Portuguese (pt-BR) are first-class product languages.** Both are release targets for the user-facing interface and for user and contributor documentation.
- **Other languages are welcome** once the localization infrastructure described below exists, but they are not release-gating.

## Current status

| Surface | en-US | pt-BR |
| --- | --- | --- |
| Native browser chrome (`apps/desktop/*.cpp`) | Complete (hard-coded strings) | Not available |
| Internal pages (`openbrowser://` pages in `apps/desktop/internal_pages.cpp`) | Complete (hard-coded HTML, `lang="en"`) | Not available |
| Accessibility names and tooltips | Complete (hard-coded strings) | Not available |
| README | [`README.md`](../README.md) | [`README.pt-BR.md`](../README.pt-BR.md) |
| Contributor guide | [`CONTRIBUTING.md`](../CONTRIBUTING.md) | [`CONTRIBUTING.pt-BR.md`](../CONTRIBUTING.pt-BR.md) |
| Security policy | [`SECURITY.md`](../SECURITY.md) | [Summary](../SECURITY.pt-BR.md); reports may be written in Portuguese |
| Technical documentation (`docs/`) | Canonical | Selected [build](building.pt-BR.md), [architecture](architecture.pt-BR.md) and [roadmap](roadmap.pt-BR.md) guides |

Openbrowser does **not** yet have a localization layer. Every user-facing string in the native UI and internal pages is an English literal at its call site, so there are no translation keys to keep in sync, and no runtime locale selection or fallback exists. The pt-BR user interface is therefore **not implemented**, and no release may claim pt-BR UI support until the work below has shipped and been verified.

## Target architecture

The localization layer must respect the existing dependency rule: the engine-independent core must not depend on CEF, Chromium or platform UI types.

1. **Message catalog in the core.** A small engine-independent module (for example `src/core/i18n/`) owns stable message keys, an `en-US` catalog and a `pt-BR` catalog. Keys are descriptive and namespaced (`tabs.close_active.tooltip`), never the English text itself.
2. **Deterministic locale resolution.** The browser resolves an explicit user preference first, then the operating-system UI language, then `en-US`. Resolution follows the chain `pt-BR → pt → en-US`. A missing key always falls back to the `en-US` message, never to an empty string or to the key.
3. **Placeholders, not concatenation.** Messages with dynamic values use named placeholders (`"Close active tab {title}"`) so that translators can reorder them. Plural-sensitive messages use explicit plural forms.
4. **Catalog parity is a CI invariant.** A Core CI test fails when a key exists in one first-class catalog but not the other, when placeholder sets differ between translations of the same key, or when a catalog contains duplicate keys.
5. **Native chrome and internal pages share one catalog.** Internal pages receive localized strings from the browser process. They set `<html lang>` to the resolved locale and never fetch translations from the network.
6. **Accessibility text is localized too.** Accessible names, tooltips and announcements are user-facing text and follow the same rules.
7. **No network dependency.** Catalogs ship with the browser. Localization must not add browser-owned egress.

## Contributor rules

- Do not add new hard-coded user-facing strings once the catalog exists. Add a key to **both** first-class catalogs in the same pull request. If you cannot write the pt-BR text, mark the pull request as needing a pt-BR translation so a reviewer can supply it before merge.
- Use Brazilian Portuguese conventions (for example *aba*, *baixar*, *configurações*, *favoritos*) and keep terminology consistent with the existing pt-BR catalog.
- Keep product names untranslated: *Openbrowser*, *Aura*, *Network Lab*, *Focus Queue*.
- Translated documentation must state which English revision it tracks and must be updated, or explicitly marked as outdated, when the English source changes materially.

## Verification checklist for the pt-BR UI milestone

- Catalog parity test passes in Core CI on Linux, Windows and macOS.
- Locale resolution and fallback tests cover `en-US`, `pt-BR`, `pt`, an unsupported locale and a missing key.
- A packaged Windows build launched with the pt-BR preference shows no English strings in browser chrome, panels, internal pages, tooltips or accessible names, except product names.
- Layout review confirms that longer pt-BR strings do not clip in the tab strip, toolbar, sidebar, panels or dialogs.
