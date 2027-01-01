# Fresh starter library and configurable primitives

The sandbox now starts from a separate `saves-v2` library containing only **half adder** and
**full adder**. Original player saves and templates remain in their existing folders; they are
not migrated, deleted, or automatically included in the new library. Normal play starts on an
empty canvas until a circuit is loaded or built.

## Initial content and storage

On Windows, the active library is `%APPDATA%/LogicSandbox/saves-v2/`. First initialization writes
only `chips/half adder.json` and `chips/full adder.json`. The supplied full adder retains its two
half-adder references. Both files are embedded at build time from `starter/chips/`; initialization
does not require the source checkout or loose files at runtime.

Initialization runs once on the first played step when the root is absent. An existing root,
including an empty one or one with edited/deleted starter chips, is left alone. An I/O failure is
reported and any partial new root is retained for inspection; it is not silently overwritten on
the next launch. No library operation writes into the original `saves/` or `templates/` folders.

Load and the Templates page share those same chip definitions. Loading uses the existing Insert
contents action. Placing from Templates resolves the library dependencies and wraps the result
as one chip; reading the full adder as a flat fragment would otherwise leave empty inner boxes.
The page includes reusable library designs plus separately authored templates from `templates-v2/`.
A separately authored template of the same name takes precedence on that page. Authoring templates
remain outside the reference library so their expanded entities cannot shadow a library dependency.
An explicit Save still writes the established library/package formats; only initialization is
limited to the two chip files.

## Primitive palette

KEY (Keypad), PIN (Pinpad), and Splitter are removed from placement. All other prior primitive
pieces remain: gates, power, lamp, relay, IN/OUT, pack/unpack BUS ends, CLK, button, displays, and
probe. The enum values, serializers, simulation, and legacy interaction for the removed palette
pieces are retained. A legacy wider bus is also read at its original width.

## Configuration menus

Right-click an already placed BUS or CLK to open its settings. Typing replaces the selected draft;
Apply or Enter commits. Cancel, Escape, right-click, or a click outside discards the draft. Canvas
editing and camera zoom/pan are captured while this menu is open. Wiring cancellation keeps its
existing right-click priority. Inside chips remains read-only.

BUS uses integer widths **1..16**, default 8. The same bounds apply to +/- keyboard edits.
Changing width disconnects the bus wire and removes wires on bit pins that no longer exist;
retained bit pins keep their wiring. Disconnected destinations are marked dirty so old arrived
values do not remain latched by accident. Cancelling a menu never clamps a legacy wider bus.

CLK uses **complete pulses per simulation second**, as confirmed by the owner. One pulse is one
high phase plus one low phase. The stored `period` is a half-period, so `period = 1/(2*rate)`.
The editable range is **0.0625..30 pulses/sec**, default 1. The upper bound allows two phases at
the default 60 simulation steps/sec. The panel's time scale changes wall-clock speed; FPS is
independent. Applying a rate resets the phase timer while preserving the running/stopped switch
and current output level. +/- doubles or halves the rate within the same bounds.

The context menu is drawn as a focused modal overlay. Other screen labels are temporarily omitted
while it is open because ScreenCanvas batches shapes before text; the world remains visible.
No engine changes or extra debug-console commands are needed.

## Verification scope

The tests cover first initialization and subsequent edits/removals, exactly two initial entries,
shared library-file placement through the palette, all four half-adder and all eight full-adder
input combinations, nested half-adder contents, legacy piece serialization, bus wire cleanup and
disconnected signals, invalid/cancelled drafts, clock frequency/serialization, and captured canvas
input. Native captures inspect the palette, two-item Load list, Templates page, both chip interiors,
and BUS/CLK menus. Validation artifacts and final executable hashes are recorded separately in the
dated local review; earlier optimization/browser evidence remains historical and unchanged.
