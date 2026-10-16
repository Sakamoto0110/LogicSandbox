# Plan: chips, and an 8-bit adder

**Status:** done (2026-10-16): see the README. The owner's request: a new anchor, an 8-bit adder built in the
sandbox; a template becomes a box ("chip") showing its pins, and zooming in shows its gates; clocks
and anything else needed; any change to the engine, the C API, or the editor is allowed. Decided
with the owner: a chip's pins are its sources and lamps **and** new port pieces; semantic zoom; a
chip is read-only and can be exploded back into loose pieces; commits along the way, one push at
the end.

## Engine

- `visible` (`bool`, default `true`) on `Shape`, `Sprite`, `Text`, and `Path`: a hidden one is neither
  drawn nor picked, keeps its place, and is saved. The game hides a closed chip's insides with it.

## Pieces

- New kinds, after the old ones (scenes keep their values): `In` and `Out` (ports), `Clock`, and
  `Chip`. The hotbar gains In, Out, and Clock (slots 12 to 14, by click; keys 1 to 9 unchanged);
  slots shrink to 40 pixels so 14 fit.
- `Piece` gains `label` (shown beside ports, sources, lamps, and clocks; a chip's pins take their
  ports' labels) and `period` (a clock's half period, in seconds).
- An **In** port has an input and an output: its output is its input when wired, else its switch
  (a click toggles it, as a source). An **Out** port passes its input to its output and lights when
  high. Both are small boxes drawn by the game, labelled.
- A **Clock** has one output that flips every `period` seconds while it runs; a click starts or
  stops it, and + / - halve or double the period.
- **L**, with one piece selected, types its label (the template name prompt).
- Pieces may have several outputs: `PieceGeometry::outputs`, `PieceState::outputs`, and
  `Wire::fromPin` (saved; old scenes read 0).

## Chips

- Placing a template makes a **chip**: a `Piece` of kind `Chip` with a `Chip` component (its name,
  its outputs, and the scale of its content), and the template's entities inside it, each with an
  `Inside` component: the chip, its port number (or -1), and its transform in the chip's content
  space (the template's coordinates, its middle at 0, 0). Chips nest: a template may hold chips.
- **Pins:** the inner sources and In ports are the chip's inputs, its lamps and Out ports its
  outputs, each ordered top to bottom (then left to right), labelled by their labels. The body is
  120 units wide and 24 units per pin tall; inputs on the left, outputs on the right.
- **Signals** run inside as outside. A chip's input reaching it marks its input ports; an input
  port inside a chip reads the chip's input instead of its switch; an output port's change marks
  the chip, whose output follows it. A wire's signal travels its length in world units, so the
  small wires inside a chip are quick.
- **Semantic zoom:** a chip closed on screen is an opaque box with its name and pin labels; once
  its body is at least 160 pixels tall on screen it opens: the body turns translucent and its
  content shows, drawn by the engine at the chip's place and scale (the game keeps the insides'
  world transforms from their local ones, and hides closed content with `visible`). Inner chips
  open the same way as the zoom grows.
- The insides are not picked, selected, or wired by the player (read-only). **X** (and an
  Explode button) explodes a selected chip into its loose pieces at full size, rewiring its outside
  wires to its ports; a source or lamp that was a port becomes an In or Out port so its wires hold.
- Saving, copying, deleting, and making templates take a chip with all its insides.

## The anchor

- `logic-tests --write-adder` builds, with the game's own functions: a **half adder** (XOR, AND;
  ports A, B, S, C), a **full adder** (two half-adder chips and an OR; A, B, Cin, S, Cout), and an
  **8-bit adder** (eight full-adder chips in a ripple; A0-A7, B0-B7, Cin, S0-S7, Cout), each saved
  as a template; then a demo circuit (17 switches, the adder chip, 9 lamps) saved as
  `scenes/adder8.scene`, the project's start scene, and the templates copied to `examples/`.
- Tests: the half adder's and full adder's truth tables through their chips; sums of the 8-bit
  adder (0 + 0, 1 + 1, 200 + 100, 255 + 255 + 1), read once the signals settle; explode, copy, save,
  and load with chips; the clock's period; the visible flag.
