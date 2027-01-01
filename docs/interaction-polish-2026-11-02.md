# Interaction, display layout and menu polish

Date: 2026-11-02. Local, uncommitted Windows Release delivery on the existing working tree.

## Requested changes

| Item | Result |
|---|---|
| 1: Undo / redo | Ctrl+Z undoes an authored edit; Ctrl+U, Ctrl+Y and Ctrl+Shift+Z redo. A drag is one transaction. New edits clear redo; selection/navigation/no-op gestures do not. |
| 2: Leads following a moved display | Both selected endpoints move all authored bends. A single moving endpoint carries its nearest authored bend; the farther route stays anchored. Electrical endpoints are unchanged. |
| 3: Thick wires | Their width is presentation, not a performance optimization. Buses use 7 world units and single-bit wires 3, scaled through their chip spaces and zoom. No thickness change was requested after clarification. |
| 4–5: Internal editing | Revealing contents does not unlock them. Double-click enters the chip; E toggles the current instance's lock. R/F transform selected editable contents. History keeps the current chip context when it survives the edit. |
| 6 and 12: Display decoder placement | A separate local package puts the four BCD decoders on the inner sides, facing their displays, and reroutes each display level. Existing packages are retained. |
| 7: Legacy Splitter appearance | Left unchanged after the owner's clarification: minimum priority. |
| 8: Deep zoom | A further zoom-in over a chip at the camera limit focuses its full-size inside view. Esc or the breadcrumb returns. |
| 9: Indirect routes / routes through chip bodies | The four revised display levels use the existing obstacle-aware physical router. This is not a global rewrite or a guarantee for every legacy route. General routing remains low priority. |
| 10: Independent dimensions | Eight handles: side centers resize one axis, corners both; Shift preserves aspect ratio. Device faces scale independently on X/Y. |
| 11: Node explanation | See the legend below. |
| 13: Open every chip | Open all / Close all reveals or hides contents recursively, including board bounds. It does not unlock chips or replace simulation logic. |
| 14: Bus hover | Highlights the bus fanout, its pack input leads, unpack output leads and visible endpoints. It does not trace beyond arbitrary logic gates. |
| 15: Initial state | The interactive game starts paused at 1x. Tests explicitly run at their chosen speed; the shot tool explicitly runs at 16x. |
| 16: Start menu | Dark laboratory styling with two vertically stacked buttons: Play and Quit. Play enters the paused workbench; its click never places a component. |
| 17: Contextual pause menu | Esc shows Resume / Quit only when a tool, dialog, selection or chip view does not already own it. Resume restores the earlier pause state. |

## Node legend

- A filled pin is an output; a ring is an input.
- An authored wire bend controls its route, not its electrical endpoints or propagation delay.
- Junction markers describe routes meeting there; dragging one moves its participating routes without rewiring them.
- A Relay is a one-input routing component: it passes its input onward through the ordinary signal-step model.
- A legacy Splitter has independent horizontal and vertical channels, not one joined four-way signal.

## History boundaries

History captures only when an authored mutation starts, keeps changed entity records, and does
no snapshot work on idle frames. It retains at most 32 edits and trims older entries when the
changed-entity budget exceeds 200,000, retaining the latest large operation. It restores creation,
deletion, containment, pins, labels, transforms, settings and authored wire bends, including
remapping surviving references to recreated entities. Unrelated live signal state is retained;
newly restored pieces initialize through the existing signal machinery. It is not time travel:
clock time, queued input, simulation history and external save-file writes are not rewound.
History is session-local and is not serialized into circuit packages.

## Native exit boundary

PixieEngine adds `RequestPlayerExit` and `PlayerExitRequested` in `PlayerExit.hpp`, backed by
the World's context. `ProjectApp` closes its own Window after observing a request and keeps
normal shutdown. Embedded hosts retain their own lifetime. This does not change Project's
virtual interface or object layout. The engine proposal is PIXIE-PROPOSAL-020.

## Validation

- All Release targets built; CTest passed all **163 tests**, zero failed checks, in **107.84 s**.
- Eleven focused polish cases cover creation/move undo and redo branching; deleted chip,
  containment and surviving wire-reference restoration; terminal bends; independent resize;
  unlocking/reveal-all; bus fanout; menu input isolation and pause restoration; contextual Esc;
  zoom-limit focusing; and undo while remaining in a chip editor.
- The legacy device-face test now holds Shift for its proportional-scale case. Independent
  axis resizing has separate coverage.
- `logic-modular --polish <source-package> <new-output-package>` refuses an existing output,
  uses private user data, reloads its result and operates the calculator through the normal
  game input path. It verified 123 + 456789 = 456912 and 123 - 456789 = -456666.
- The revised package retains **65,944 pieces, 98,018 wires and 2,308 chips**. It is available
  locally under Load → codex → `codex: modular calculator polished`. The previous codex copy
  and original circuit packages remain available; the user's last-save selection is retained.
- Native player start-screen and revised-display PNGs were rendered and visually inspected.
  The display screenshot deliberately uses the shot tool's running 16x mode; the interactive
  player still starts paused at 1x.

Evidence: `build/polish-build-final.log`, `build/polish-tests-final.log`,
`build/polish-focused-final.log`, and `build/polish-audit/` (layout receipt, screenshots,
private user data and binary fingerprints). The earlier ~100 FPS benchmark predates these
changes; no new comparable native-player performance claim is made here, especially for
the much more expensive fully revealed calculator.
