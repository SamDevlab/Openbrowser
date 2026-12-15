# Utility panel localization

Downloads, Library, and Network Lab use the browser's selected locale for their
labels, controls, and empty states. The desktop settings owner calls
`SetPanelLocale` when applying the language preference. Panels use the selected
locale when rebuilt or opened. An already visible panel may need to be reopened
to reflect a language change.

Add matching entries to `src/core/localization/panel_en_us.inc` and
`panel_pt_br.inc`. Keep named placeholders identical. Use explicit `.one` and
`.other` entries for counts and `PanelPlural` at the call site. Protocol
names, query syntax, URLs, user-provided titles, and raw diagnostic values remain
unchanged.

Run `python -m unittest tests/panel_localization_tests.py` from the repository
root to check catalog parity and references. Core catalog validation also
checks the entries after they are included in the main catalog.
