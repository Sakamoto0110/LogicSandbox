# LogicSandbox

A game on PixieEngine; README.md describes the game, the project's files, and how to play it.

## The engine

PixieEngine is at `C:\Users\Sakamoto\dev\PixieEngine`, and the build takes it as
`PIXIE_ENGINE_DIR`. Never record its path in the project: the editor passes it when it builds the
game. README.md records the engine commit the game was last built and tested against; update it when
you build and test against a newer one.

The engine never depends on the game. Anything the game needs from the engine is first recorded as a
proposal in the engine's repository (`docs/proposals/`, under its documentation policy,
`docs/governance/documentation-policy.md`), and only then built there.

## Build and test

From this folder:

```bash
cmake -S . -B build -DPIXIE_ENGINE_DIR=C:/Users/Sakamoto/dev/PixieEngine
cmake --build build --config Release
ctest --test-dir build -C Release
```

When `cmake` and `ctest` are not on `PATH`, they are Visual Studio's, in
`C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`.

`bin/Release/logic-tests --write-scene scenes/main.scene` makes stage 1's scene again with the tests'
gestures; `bin/Release/logic-tests --write-adder scenes/adder8.scene examples/templates` makes the
8-bit adder's scene and its templates (also into the player's templates folder);
`bin/Release/logic-tests --write-saves examples/saves` saves the lamp's and the adder's demos into the
player's saves (both forms: the library and bundles) and copies them to `examples/saves/`. The start
scene, `scenes/start.scene`, is empty.
`bin/Release/logic-shot . <out.png> --zoom <z> --center <x>,<y>` renders the project at a zoom and a
center into a PNG, to look at the game without computer use.
`assets/` holds copies from the shared resources (`vdr cp`), never edited here, and is committed so
a clone builds without the store. `build/` and `bin/` are made by the build.

## Commits

Each commit is one kind: `(feat)` for the game, `(docs)` for documentation alone, with a short
subject and a body that says what changed. No `Co-Authored-By` or any other AI attribution line.
