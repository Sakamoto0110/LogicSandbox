# LogicSandbox

A sandbox of logic circuits on PixieEngine: place gates, power sources, lamps, relays, ports, and
clocks, wire outputs to inputs, and light a lamp; save parts of a circuit as templates, which come
back as chips, boxes with pins you can zoom into; and save circuits to disk, each with the circuits
inside it. Stage 1 and 1.5 of the engine's PIXIE-PROPOSAL-009 (PIXIE-TODO-032 to 035); stage 2
(PIXIE-TODO-036), its anchor an 8-bit adder built of chips, is one of the saves. The start scene is
empty: Load brings a saved circuit in.

## Play

| Input | Effect |
|---|---|
| 1 to 9, or a click on the bar | Chooses a piece: power source, lamp, AND, OR, NOT, XOR, NAND, NOR, XNOR; BUF, the relay, the In and Out ports, and the clock from the bar |
| Left click on empty space | Places the chosen piece there, on a grid of 16 units; places another on the next click |
| Esc, right click | Puts the chosen piece down (or cancels a wire) |
| Right click on a ring with a wire | Removes that wire, when no wire is being drawn and no piece is chosen |
| Click a dot (an output), then a ring (an input) | A wire between them; clicks on empty space between add bends it passes through |
| Click on a piece or a wire | Selects it; Shift adds or removes it from the selection |
| Click on a bend of a selected wire | Selects that bend (drawn filled; the wire's other bends are rings) |
| Drag a piece | Moves the selection; wires follow |
| Drag on empty space | A box: selects the pieces whose centers are in it and the wires between them; Shift adds to the selection |
| Click a power source, or an In port with no wire into it | Switches it on or off |
| Click a clock | Starts or stops it |
| R / F | Turns the selection a quarter / mirrors it |
| + / - | More or fewer inputs on the selected gates (1 to 4; wires to removed inputs go); a selected clock's half period halved or doubled (1/16 s to 8 s) |
| L | Types the label of the one selected piece (as a template's name); Enter sets it |
| X | Takes the selected chips apart into loose pieces |
| Del | Removes the selected bend, and the wire routes again through the others; without one, the selected wires and pieces, with the pieces' wires |
| Middle drag, wheel | Pans, and zooms around the cursor; a chip opens once what is inside it is drawn at 0.3 of its size |
| Ctrl + C | Copies the selected pieces and the wires between them |
| Ctrl + V | Pastes the copy around the cursor, with new pieces, selected |
| Tab | Switches the hotbar between the pieces and the templates |
| 1 to 9, 0 (Templates page) | Chooses one of the first nine templates, or opens the menu of all; a click on a slot or a row does the same |
| Left click with a template chosen | Places it as a chip at the mouse, new and selected; places another on the next click |
| T | Makes the selected pieces a template: type its name (letters, digits, spaces, -), Enter saves, Esc gives up |
| Ctrl + N | A new, empty circuit; the one on screen goes, unsaved |
| Ctrl + S | Saves the selection, or with nothing selected the whole circuit, under a name you type (the last one given comes back); see [Saves](#saves) |
| Ctrl + O | The menu of saves: a whole circuit replaces the one on screen, a part is added in the middle of the view, selected; signals start dark and run again |

A wire starts only at an output and ends only at an input; an output feeds any number of wires,
an input takes one. A gate cannot feed itself, and a wire cannot cross or touch another, unless both
come from the same output. While wiring, the inputs a wire may end at are lit, the others dimmed,
and the wire snaps to a lit input near the cursor. The game says why when it refuses.

A change of an output runs down its wires at 240 units per second, drawn as the wire's color
changing from its start; a piece evaluates one step after a change reaches it, so a loop oscillates
at a pace you can watch. When a lamp lights, the game says so, and the sandbox goes on.

The toolbar along the top, beside the hotbar, has Delete, Copy, Paste, Template, Explode, New, Save,
and Load, which do what Del, Ctrl + C, Ctrl + V, T, X, Ctrl + N, Ctrl + S, and Ctrl + O do, except that the Paste button pastes 32 units
aside from the copy, further at each paste. A button with nothing to act on is dimmed, and a hovered
one names its key. The copy stays in the game, not in the system's clipboard.

An **In port** has an input and an output: its output is its input when a wire comes into it, else
its switch. An **Out port** passes its input on and lights when high. A **clock** flips its output
every half period while it runs. Any piece can carry a label (L), drawn inside a port's box and under
anything else once it is large enough on screen to read.

A template is a part of a circuit kept under a name, in `templates/<name>.json` in the game's folder
of player files; one of the same name is replaced. Its pins are its power sources and In ports
(inputs) and its lamps and Out ports (outputs). Its meta holds the name, its inputs and outputs, and
its pieces and wires. The hotbar's Templates page lists them by name: each slot shows the start of
its name and its inputs > outputs, and a hovered one says the whole; the tenth slot, "...", opens a
menu of them all. The name is typed from the keys as on a US layout, without accents: the engine's
input has no typed text yet.

A placed template is a **chip**: a box with its name, its inputs on the left and its outputs on the
right, top to bottom as its ports lie, labelled by their labels. Its circuit runs inside it: a signal
into a pin reaches the port behind it, and a port's change comes out of its pin. Zoomed out, a chip
is closed and shows only its name and its pins' labels; it opens once its box is 160 pixels tall on
screen and what is inside it is drawn at 0.3 of its size or more (the 8-bit adder at a zoom of about
2.5), and its gates and wires show inside it at its scale, still running, chips inside chips opening
the same way. An open chip draws a line from each pin to its port inside, in the signal's color,
along the pin's row and then the port's, the turns fanned out so no two lines cross. A chip is read-only: X takes it
apart into its loose pieces at full size, its outside wires on its ports (a source or a lamp that was
a pin becomes an In or Out port). Saving, copying, deleting, and making templates take a chip with
everything inside it.

**The 8-bit adder**, the save "adder 8 demo": a half adder (an XOR and an AND), a full adder of two half-adder
chips and an OR, and an 8-bit ripple adder of eight full-adder chips, between 17 switches (Cin, A0 to
A7, B0 to B7) and 9 lights (S0 to S7, Cout), set to 100 + 55 = 155. Click the switches to add other
numbers, and zoom into the chip to watch the carry ripple through the full adders, down to the gates.
`examples/templates/` holds the three templates; `logic-tests --write-adder` also puts them in the
player's templates folder, so they are on the Templates page.

## Saves

Circuits are saved in `saves\` in the game's folder of player files (`%APPDATA%\LogicSandbox\saves\`
on Windows), in two forms at once, both JSON:

- `saves\circuits\<name>.json`, the library: one circuit's own level per file, the pieces and wires
  right in it, each chip in it written as an empty box naming its circuit (a reference). Saving a
  circuit writes it and every circuit inside its chips, down to the gates, each once: saving the
  adder's demo writes "adder 8 demo", "adder 8", "full adder", and "half adder". Loading resolves the
  references in the library, so a circuit improved later is what every circuit using it loads; one
  that names a circuit missing from the library loads nothing, and says which.
- `saves\bundles\<name>.json`: the circuit and every circuit it uses, once each, in one file, which
  loads without the library.

A save is the selection (its pieces, and the wires between them), or with nothing selected the whole
circuit; a lone chip selected is saved as what it holds. A lone piece the hotbar already gives (a gate,
a port, a source, a lamp, a relay, a clock) is never saved: Save says so before asking for a name, as
T does for templates. Two chips of one name that hold different circuits are refused. The message
says where the files went. Each circuit file is a set of entities as the engine writes them, with the
meta `{"kind": "circuit", "name", "whole", "pieces", "wires", "inputs", "outputs", "uses"}`; a
bundle is `{"format": "logic-circuit-bundle", "version": 1, "root", "circuits": {name: circuit}}`.

The saves "lamp demo" (stage 1's circuit) and "adder 8 demo" are made by `logic-tests --write-saves
examples/saves`, which puts them in the player's saves and copies them to `examples/saves/`. In the
editor's viewport, Ctrl + S also saves the project's scene, since the editor saves on Ctrl + S whatever
has focus: two different files, so nothing is lost.

## The project

- `LogicSandbox.pixie` and `scenes/start.scene`, its start scene, empty. `scenes/adder8.scene`: the
  8-bit adder's demo as a scene, made by `logic-tests --write-adder scenes/adder8.scene
  examples/templates`, which also makes the templates in `examples/templates/` and the player's
  templates folder. `scenes/main.scene`: stage 1's circuit, two sources into an AND and the AND into a
  lamp through a bend, made by `logic-tests --write-scene scenes/main.scene` with the tests' gestures.
  The editor opens and saves the start scene.
- `examples/saves/`: the demos' saves, as `logic-tests --write-saves examples/saves` makes them.
- `assets/`: from the shared resources, never edited here: the `logic-gates` sprites (`vdr cp
  [logic,sprite] ./assets/`), `gates.json` (`vdr cp gates.json ./assets/`), and Inter with its license
  (`vdr cp inter ./assets/`). The world draws the 256-pixel sprites, the bar the 32-pixel ones.
- `src/`: the game, built as the static library `LogicSandbox-game`.
  - `Pieces`: what a piece is, its truth table, its look, and its pins, at the anchors of
    `gates.json` turned and mirrored with the piece (`SpritePoint`), or on a box's sides.
  - `Chips`: a placed template as a chip, the `Inside` and `Chip` components, the content's place in
    the World (`PlaceContents`, hiding a closed chip's content with the engine's `visible`), and
    exploding a chip.
  - `GateShapes`: `gates.json`, built into the game by `CMakeLists.txt`, so it is never read at run
    time.
  - `Wires`: routes (horizontal and vertical runs through the bends, rounded by the engine's
    `Path`), the wiring rules, moving wires with their pieces, and removing wires and bends.
  - `Library`: the saves: a circuit and the circuits inside it into the library and a bundle
    (`SaveToLibrary`), the Load menu's list (`ListSaves`), loading with references resolved down to
    the gates (`LoadFromLibrary`), and New (`ClearCircuit`).
  - `Saves`: copy and paste, as sets of entities pasted under new scene IDs, and templates
    (`CountPins`, `SaveTemplate`, `ListTemplates`, `PlaceTemplate`).
  - `Signals`: one step of the circuit, which does not depend on the order entities are visited in:
    clocks, chips and their ports, and wires measured in world units.
  - `Sandbox`: the player's gestures, the pins, the selection and its box, the wire being drawn, the
    bar, the toolbar, and the messages.
  - `LogicSandboxProject`: the `Project` the engine runs.
- `tests/`: the game's own tests (`logic-tests`), with the engine's test harness copied in. They
  keep their saves in a temporary folder of their own (`PIXIE_USER_DATA`), never the player's.
  `Adder.hpp` builds the adder's templates and demo, for the tests and `--write-adder`.
- `docs/plans/`: the plans the work followed.

`Piece`, `Wire`, `Inside`, and `Chip` are the scene's components; what a signal is doing is the
game's and is not saved.

## Build, play, and test

The editor builds the project when it opens it (`PixieEditor --project <this folder>`). By hand, in
the Visual Studio developer prompt, from this folder:

```bash
cmake -S . -B build -DPIXIE_ENGINE_DIR=C:/Users/Sakamoto/dev/PixieEngine
cmake --build build --config Release
bin/Release/LogicSandbox
ctest --test-dir build -C Release
```

The player takes the engine's options (`--quit-after`, `--screenshot`, `--ups`, ...). `build/` and
`bin/` are made by the build.

`bin/Release/logic-shot . <out.png> [--zoom z] [--center x,y] [--seconds s] [--size WxH]` saves a
picture of the project as the player draws it after playing a few seconds, at any zoom and center,
rendered in a hidden window: a way to look at the game, such as an open chip, without anyone at the
computer.

Last built and tested against PixieEngine `dc758e3` (which adds `visible` to drawables).

## What only real input can check

The tests drive the game with input written by hand. Stage 2 was also played with computer use
(the wheel to zoom into the 8-bit adder down to a half adder's gates, clicks on its switches), which
found two of its fixes. These still need a person:

- whether 10 view pixels around a pin is easy to hit, and the 18 pixels a wire snaps from feel right;
- how pins grow under the mouse, and whether lit and dimmed inputs read clearly while wiring;
- how dragging feels on the grid of 16 units, and whether the piece's ghost under the cursor helps;
- whether the hotbar's names on hover, its key numbers, and the help line are readable;
- routes after moving pieces: a moved piece routes its wires again even when they then cross another
  (the rule is checked when a wire is made, not when a piece moves); the same after removing a bend;
- whether 6 view pixels around a wire is easy to hit, and whether a selected wire, its bends, and the
  selected bend read clearly;
- the signal's pace (240 units per second) and the look of a front running down a wire;
- the zoom at which a chip opens (its content at 0.3 of its size), and how its content, labels, and
  the lines from its pins to its ports read at each depth;
- whether ports' labels inside their boxes, and chips' pin labels, are readable when small.
