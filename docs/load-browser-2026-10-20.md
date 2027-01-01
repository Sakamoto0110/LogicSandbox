# Load browser and saved-content classification

The Load list previously exposed storage folders as content types. A simple reusable gate circuit
appeared under templates, a nested one under chips, and the transport copy appeared again under
bundles. Long lists extended beyond the window. This delivery classifies content by its use and
provides a bounded, scrollable browser.

## Player behavior

| Group | Meaning | Action |
| --- | --- | --- |
| Circuits | A whole saved canvas | Open: replace the current circuit |
| Devices | A reusable design with controls/displays directly in its saved level | Insert contents at the view center |
| Chips | Other reusable logic, with or without nested chips | Insert contents at the view center |
| Portable packages | A portable copy with its dependencies included | Open or Insert contents, according to its root |

Circuits and Devices start expanded. Chips and Portable packages start collapsed; toggles are
retained for subsequent openings in the same session. Packages remain accessible as independent
copies, even when their names match library items. No save is deleted or deduplicated.

Load does not automatically wrap an inserted design in a chip. The separate Templates hotbar,
T shortcut, and template files keep their existing authoring/placement behavior. The Chips group
describes reusable content rather than promising a different loading action.

Rows show the saved name, action, top-level piece/wire counts, and input/output counts. They do
not claim to show expanded entity counts: the calculator demo can contain one top-level chip
whose internal simulation contains thousands of pieces. Long labels are truncated for display
at UTF-8 boundaries; the stored name and path are retained.

The list supports wheel scrolling, a draggable scrollbar, Page Up/Down, Home/End, and collapsible
groups. Drawing and hit testing use the same full visible rows. Resizing and collapsing clamp the
scroll position. Escape, Ctrl+O, right-click, or a click outside dismisses it; a dismissal click
does not place a piece. While open, the browser captures camera and editing input. Windows below
840 pixels wide show the browser without the surrounding HUD to prevent overlap. Extremely small
windows show an enlarge-window message when there is room for it.

## Storage and compatibility

- New reusable logic is saved under `saves/chips/`, regardless of nesting. Reusable designs with
  top-level interface pieces use `saves/devices/`; whole canvases use `saves/circuits/`.
- `saves/templates/` and legacy partial circuits remain readable. Listing never moves or rewrites
  files. An explicit save still replaces/shelves that name under the existing save behavior.
- New circuit metadata includes a `device` flag. Legacy device-shelf entries use that shelf as
  fallback; legacy parts in `circuits/` without the flag inspect their component kinds.
- Packages remain format `logic-circuit-bundle`, version 1. New packages include optional root
  metadata before the circuits map. Old readers ignore the added field; current readers still
  support legacy layouts, including maps whose first circuit is not the declared root.
- A package's counts and loading mode come from that package, never a same-named library file.
  Common ordered headers use a bounded metadata read; other legacy layouts fall back to a full read.
- Selecting a library entry loads that exact root file, even when another shelf has the same name.
  A changed replacement/insertion mode, or a changed package root, is rejected before modifying
  the current world. This is a check of those fields, not a full concurrent-file-change guarantee.

`LoadBrowser` owns the catalog, grouping, visible rows, input, and drawing. `Library` retains file
classification/metadata and loading. `Sandbox` routes the existing Load command through this
browser; simulation and signal timing are unchanged by this delivery.

## Verification

- Debug and Release player/test builds succeeded with the project's warning policy.
- Full Release suite: **115 tests, zero failed checks**.
- Focused Debug checks: **24 executed, zero failed checks** across browser, library, toolbar,
  signal, junction, and pause/step cases.
- A separate test-only mutant misclassified whole packages as Circuits. The classification test
  rejected it; product source was not modified for this check.
- Four native screenshots checked the actual 71-entry catalog: initial, expanded Chips, expanded
  Portable packages, and a narrow window with a synthetic long UTF-8 label. The native fixture
  deliberately uses an empty canvas to inspect Load; these are not calculator performance runs.
- Original player data and the private validation copy were fingerprinted against their existing
  manifests: **79 + 79 files unchanged**.

The previous performance delivery and evidence remain separate in
[the optimization integration record](optimization-integration-2026-10-20.md). Its executable hash
describes that earlier build. The browser delivery has a new executable and evidence manifest.
Checks above are author verification; independent acceptance, a commit, main-branch integration,
and publication are not claimed.
