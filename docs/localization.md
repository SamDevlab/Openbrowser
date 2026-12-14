# Localization

Openbrowser core provides a small, engine-independent localization layer in
`core/localization/localization.h`. It has no CEF, Chromium, UI-framework or
network dependencies. The first catalogs are en-US and pt-BR; this is a core
foundation and does not mean the desktop interface is fully localized.

## Locale selection

Locale selection is explicit and deterministic. `DetectLocale` checks the
ordered preferred-language tags supplied by the caller, then the supplied
system locale, then falls back to en-US. The API does not read environment
variables or platform settings itself. Tags are case-insensitive, surrounding
ASCII whitespace is ignored, and `_` is accepted as a separator. `pt` and
`pt-BR` select pt-BR; `en` and English regional tags select the en-US catalog.
Unsupported tags resolve to en-US.

## Catalog use

Use `Translate(locale, key, arguments)` with stable string keys. Arguments use
named `{name}` placeholders, so translated sentences can reorder values. A
missing localized key falls back to English. An unknown key is returned as-is,
and a missing interpolation value leaves its placeholder visible for diagnosis.

Plural messages use explicit catalog keys ending in `.one` and `.other`. Call
`TranslatePlural` with the base key; exactly one selects `.one`, while zero and
all other counts select `.other`. The function adds a decimal `count` argument
for `{count}` interpolation. This makes plural text a translated catalog value
instead of an English suffix rule.

## Catalog checks

`ValidateCatalogs` reports duplicate English or translated keys, missing or
extra translated keys, malformed placeholders, and mismatched placeholder
names. Run it in catalog tests when adding or changing locale data. The built-in
catalog parity is covered by `openbrowser.localization`.

UI and platform integrations can adopt this API incrementally. They remain
outside this CP026 foundation and must route user-visible strings through the
core catalog in their own follow-up work.
