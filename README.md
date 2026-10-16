# LogicSandbox

A sandbox of logic circuits on PixieEngine: place gates, power sources, lamps, and relays, wire
outputs to inputs, and light a lamp. Stage 1 of the engine's PIXIE-PROPOSAL-009 (PIXIE-TODO-032);
stage 1.5 adds saves and templates.

## Play

| Input | Effect |
|---|---|
| 1 to 9, or a click on the bar | Chooses a piece: power source, lamp, AND, OR, NOT, XOR, NAND, NOR, XNOR; BUF and the relay from the bar |
| Left click on empty space | Places the chosen piece there, on a grid of 16 units; places another on the next click |
| Esc, right click | Puts the chosen piece down (or cancels a wire) |
| Right click on a ring with a wire | Removes that wire, when no wire is being drawn and no piece is chosen |
| Click a dot (an output), then a ring (an input) | A wire between them; clicks on empty space between add bends it passes through |
| Click on a piece or a wire | Selects it; Shift adds or removes it from the selection |
| Click on a bend of a selected wire | Selects that bend (drawn filled; the wire's other bends are rings) |
| Drag a piece | Moves the selection; wires follow |
| Drag on empty space | A box: selects the pieces whose centers are in it and the wires between them; Shift adds to the selection |
| Click a power source | Switches it on or off |
| R / F | Turns the selection a quarter / mirrors it |
| + / - | More or fewer inputs on the selected gates (1 to 4; wires to removed inputs go) |
| Del | Removes the selected bend, and the wire routes again through the others; without one, the selected wires and pieces, with the pieces' wires |
| Middle drag, wheel | Pans, and zooms around the cursor |
| Ctrl + C | Copies the selected pieces and the wires between them |
| Ctrl + V | Pastes the copy around the cursor, with new pieces, selected |
| Tab | Switches the hotbar between the pieces and the templates |
| 1 to 9, 0 (Templates page) | Chooses one of the first nine templates, or opens the menu of all; a click on a slot or a row does the same |
| Left click with a template chosen | Places it with its middle at the mouse, new and selected; places another on the next click |
| T | Makes the selected pieces a template: type its name (letters, digits, spaces, -), Enter saves, Esc gives up |
| Ctrl + S | Saves the circuit, replacing the last save |
| Ctrl + O | Replaces the circuit with the saved one; signals start dark and run again |

A wire starts only at an output and ends only at an input; an output feeds any number of wires,
an input takes one. A gate cannot feed itself, and a wire cannot cross or touch another, unless both
come from the same output. While wiring, the inputs a wire may end at are lit, the others dimmed,
and the wire snaps to a lit input near the cursor. The game says why when it refuses.

A change of an output runs down its wires at 240 units per second, drawn as the wire's color
changing from its start; a piece evaluates one step after a change reaches it, so a loop oscillates
at a pace you can watch. When a lamp lights, the game says so, and the sandbox goes on.

The toolbar along the top, beside the hotbar, has Delete, Copy, Paste, Template, Save, and Load,
which do what Del, Ctrl + C, Ctrl + V, T, Ctrl + S, and Ctrl + O do, except that the Paste button pastes 32 units
aside from the copy, further at each paste. A button with nothing to act on is dimmed, and a hovered
one names its key. The copy stays in the game, not in the system's clipboard.

A template is a part of a circuit kept under a name, in `templates/<name>.json` in the game's folder
of player files; one of the same name is replaced. Its meta holds the name, its inputs (input pins
not fed from inside it), its outputs (output pins that feed nothing inside it), and its pieces and
wires. The hotbar's Templates page lists them by name: each slot shows the start of its name and its
inputs > outputs, and a hovered one says the whole; the tenth slot, "...", opens a menu of them all.
The name is typed from the keys as on a US layout, without accents: the engine's input has no typed
text yet.

The circuit has one save, `circuit.json` in the game's folder of player files
(`%APPDATA%\LogicSandbox\` on Windows). Ctrl + S and Ctrl + O ask nothing first; the message says
what happened, and a file that cannot be loaded changes nothing. In the editor's viewport, Ctrl + S
also saves the project's scene, since the editor saves on Ctrl + S whatever has focus: two
different files, so nothing is lost.

## The project

- `LogicSandbox.pixie` and `scenes/main.scene`: the project and its circuit, two sources into an AND
  and the AND into a lamp through a bend. The editor opens and saves it; `logic-tests --write-scene
  scenes/main.scene` makes it again with the tests' gestures.
- `assets/`: from the shared resources, never edited here: the `logic-gates` sprites (`vdr cp
  [logic,sprite] ./assets/`), `gates.json` (`vdr cp gates.json ./assets/`), and Inter with its license
  (`vdr cp inter ./assets/`). The world draws the 256-pixel sprites, the bar the 32-pixel ones.
- `src/`: the game, built as the static library `LogicSandbox-game`.
  - `Pieces`: what a piece is, its truth table, its look, and its pins, at the anchors of
    `gates.json` turned and mirrored with the piece (`SpritePoint`).
  - `GateShapes`: `gates.json`, built into the game by `CMakeLists.txt`, so it is never read at run
    time.
  - `Wires`: routes (horizontal and vertical runs through the bends, rounded by the engine's
    `Path`), the wiring rules, moving wires with their pieces, and removing wires and bends.
  - `Saves`: the player's save of the circuit, every piece and wire as a set of entities with the
    meta `{"kind": "circuit", "pieces": N, "wires": M}`, copy and paste in the same form, pasted
    under new scene IDs, and templates (`CountPins`, `SaveTemplate`, `ListTemplates`, `PlaceTemplate`).
  - `Signals`: one step of the circuit, which does not depend on the order entities are visited in.
  - `Sandbox`: the player's gestures, the pins, the selection and its box, the wire being drawn, the
    bar, the toolbar, and the messages.
  - `LogicSandboxProject`: the `Project` the engine runs.
- `tests/`: the game's own tests (`logic-tests`), with the engine's test harness copied in. They
  keep their saves in a temporary folder of their own (`PIXIE_USER_DATA`), never the player's.

`Piece` and `Wire` are the scene's components; what a signal is doing is the game's and is not saved.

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

Last built and tested against PixieEngine `f425cb6`.

## What only real input can check

The tests drive the game with input written by hand; computer use is not used. These need a person:

- whether 10 view pixels around a pin is easy to hit, and the 18 pixels a wire snaps from feel right;
- how pins grow under the mouse, and whether lit and dimmed inputs read clearly while wiring;
- how dragging feels on the grid of 16 units, and whether the piece's ghost under the cursor helps;
- whether the hotbar's names on hover, its key numbers, and the help line are readable;
- routes after moving pieces: a moved piece routes its wires again even when they then cross another
  (the rule is checked when a wire is made, not when a piece moves); the same after removing a bend;
- whether 6 view pixels around a wire is easy to hit, and whether a selected wire, its bends, and the
  selected bend read clearly;
- the signal's pace (240 units per second) and the look of a front running down a wire.
