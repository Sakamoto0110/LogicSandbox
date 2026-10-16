# Plan: saving and loading the circuit

**Task:** PIXIE-TASK-149, under PIXIE-TODO-033 (the logic sandbox, stage 1.5), in PixieEngine's
`TASKLIST.md` and `TODO.md`.

**Status:** planned, not started (2026-10-16). Written against PixieEngine `f425cb6` and this
repository's `069df17`.

**Scope:** the whole circuit saved and loaded with Ctrl + S and Ctrl + O in the game's
`UserDataFolder`, with tests. Templates (PIXIE-TASK-150) and the hotbar's Templates page
(PIXIE-TASK-151) are not part of this plan, but the save uses the same format templates will.

## What the player gets

- **Ctrl + S** writes the circuit to `circuit.json` in the game's folder of player files
  (`%APPDATA%\LogicSandbox\` on Windows), replacing the last save, and says "Circuit saved."
- **Ctrl + O** replaces the circuit with the saved one and says "Circuit loaded." Signals start dark
  and run again, as when the game starts, so a lamp that was lit lights again.
- With nothing saved, Ctrl + O says "No saved circuit yet: Ctrl + S saves one." and changes nothing.
- A file that cannot be read changes nothing; the message says why.
- One save: the proposal asks for "the whole circuit", not a list of them.

## Design

The engine already has everything this needs (`pixie/runtime/Scene.hpp`, `UserData.hpp`): no
engine change and no proposal.

**A set of entities, not a scene file.** `LoadSceneFile` adds a scene to a World and refuses IDs
already in it, and the game cannot ask the session to build the World again from another file. So
the save is `WriteEntities` of every `Piece` and `Wire` entity, pieces first, with a meta object,
written with `SaveTextFile` (through a temporary file, so a failed write keeps the old save). Loading
removes the current pieces and wires and reads the set back with `ReadEntities(..., SceneIds::Keep)`.
It is the format templates will use, read with `SceneIds::New` instead.

**Meta:** `{"kind": "circuit", "pieces": N, "wires": M}`. `kind` tells a circuit from a template
when both are in the same folder; `ReadFragmentMeta` checks it before anything is removed.

**Component types.** The World does not carry the session's `ComponentTypes`, and `WriteEntities`
needs them. The project builds its own once, as the tests' `Rig` does:
`DescribeRuntimeComponents(types)` and then `Describe(types)`.

**Loading, outside a step (in `BeforeStep`):**

1. Read `circuit.json`; when it is missing, say so and stop.
2. `ReadFragmentMeta`: the format, and `kind` is `"circuit"`; otherwise say why and stop.
3. Keep the current circuit in memory with `WriteEntities`.
4. Destroy every `Piece` and `Wire` entity, and `Sandbox::Reset()` (selection, wire being drawn,
   press).
5. `ReadEntities` with `SceneIds::Keep`. If it fails, read back the copy from step 3 and say why.
6. Prepare the circuit as `Build` does: each piece's look (`UpdateLook`), every wire routed
   (`RouteAllWires(world, true)`), and every wire dark. `PieceState` and `WireState` are not saved;
   `StepSignals` gives them back, all marked, on the next step.

**Where the code goes:**

- `src/Saves.hpp` and `src/Saves.cpp` (new): `CircuitPath()`, `SaveCircuit(world, types, path)`, and
  `LoadCircuit(world, types, path)`, each returning a report with the message to show.
- `LogicSandboxProject`: owns the `ComponentTypes`; its `BeforeStep` checks Ctrl + S and Ctrl + O
  (`LeftControl` or `RightControl` down, `S` or `O` pressed) before `sandbox_.Update`. The three
  preparation lines of `Build` become one function (`PrepareCircuit`), used by `Build` and by
  loading.
- `Sandbox`: a public way to show a message (today `Say` is private); after a load, `Reset()`.
- `CMakeLists.txt`: `src/Saves.cpp` in the game, `tests/SaveTests.cpp` in `logic-tests`.

## Tests (`tests/SaveTests.cpp`)

`TestMain.cpp` points `PIXIE_USER_DATA` at a new folder under the build folder for the whole run, as
the engine's `UserDataTests` does, so the tests never touch the real folder. `Rig` gains a key press
with Ctrl held.

1. **Round trip.** Build the demo and run it until the lamp is lit; Ctrl + S; change the circuit
   (remove a piece, switch a source off, add a gate); Ctrl + O; run. The same pieces (kind, inputs,
   switch, position, turn, mirror), the same wires (ends by scene ID, input pin, bends), and, once
   settled, the same outputs and the lamp lit.
2. **A source saved off** comes back off, and its lamp stays dark.
3. **Nothing saved:** Ctrl + O leaves the circuit as it was and says so.
4. **A broken file:** Ctrl + O leaves the circuit as it was and says why.
5. **The meta:** `ReadFragmentMeta` of the save gives `kind` `"circuit"`, and an entity count equal to
   pieces plus wires.
6. **State after loading:** no selection, no wire being drawn, and nothing pointing at a removed
   entity.

## Steps

1. Move the preparation out of `Build` into `PrepareCircuit`; the existing 16 tests still pass.
2. `Saves`, with the project's `ComponentTypes`.
3. Ctrl + S and Ctrl + O in the project, and the messages.
4. The `Rig` helper, `PIXIE_USER_DATA` in `TestMain`, and `SaveTests`.
5. README: the two keys in the Play table, `Saves` in the list of `src/`, and where the file goes.
6. Build Debug and Release with zero warnings; `ctest` in both; play it and press Ctrl + S and
   Ctrl + O once (whether it feels right is for the owner to say).
7. Commit in this repository as `(feat)`. In PixieEngine, PIXIE-TASK-149 becomes done in
   `TASKLIST.md`, as `(docs)`, citing this repository's commit. No push without the owner's yes.

## Open questions for the owner

1. **One save or several?** The plan keeps one, `circuit.json`. Several would need names and a list,
   which is closer to the Templates page of PIXIE-TASK-151.
2. **The editor.** The editor saves the project's scene on Ctrl + S (`EditorWindow.cs`). If its
   viewport passes keys to the game in play, Ctrl + S there would do both: save the scene and the
   player's circuit. That is to be checked while building it; if both happen, the owner chooses.
3. **Without asking.** Ctrl + O replaces the circuit, and Ctrl + S overwrites the save, without
   asking first. The proposal asks for no confirmation; a confirmation would be a change of scope.
