# Localization

English is the canonical engineering language. English (en-US) and Brazilian
Portuguese (pt-BR) are first-class product and documentation languages.
Translated guides should track the English source and identify material changes
that still need translation. Product names remain unchanged across languages.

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

Other native UI surfaces can adopt this API incrementally in follow-up work.
The browser-owned New Tab page now uses en-US and pt-BR catalog messages for
its visible copy and accessible labels. Its HTML language tag follows the
locale carried by `NewTabAppearance`. Wallpaper names and external service
names remain product names. The page stays local and does not fetch translations.

## Desktop language preference

Settings offers System default, English (US), and Português (Brasil). The
selection is saved in `settings.json` as `system`, `en-US`, or `pt-BR` and is
included in the existing settings serialization. Missing or unrecognized values
use System default. Only these values are retained, and the operating system's
language list is never stored in settings.

System default checks supported UI languages in preference order. Windows uses
the user UI language list and the default UI language as a fallback. Linux uses
`LANGUAGE` and then the first available value of `LC_ALL`, `LC_MESSAGES`, or
`LANG`, ignoring encoding and modifier suffixes. Unsupported languages fall back
to en-US when no supported language is available. Explicit selections override
the system language. The preference is applied at startup and when changed in
Settings. Reload an already-open New Tab page to see the new language.

The preference localizes New Tab, Settings, toolbar and tab navigation, and
the Downloads, Library and Network Lab panels. This includes the translated
labels, tooltips and accessible names implemented for those surfaces.
Other browser surfaces and manual accessibility qualification remain in progress.
System language changes made while
the browser is running take effect when settings are next applied or the browser
restarts.

Settings messages live in `settings_en_us.inc` and `settings_pt_br.inc`, which
are included in the built-in catalogs and checked by the same parity test.
Use the named `{value}` placeholder for labels whose selected value changes.
The toolbar and utility panels use corresponding `chrome_*` and `panel_*`
catalog files. User data and raw diagnostic values are preserved as supplied.

The core's `format.h` formats numbers, binary byte sizes and calendar dates
using the selected locale without changing the process locale. Dates are
validated as Gregorian dates; callers choose the time zone before formatting.
Network Lab uses the byte size formatter for displayed transfer sizes.
