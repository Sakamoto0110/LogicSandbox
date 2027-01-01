# LogicSandbox

A game on PixieEngine; README.md describes the game, the project's files, and how to play it.

## The engine

Set `PIXIE_SDK_ROOT` to the installed SDK. Keep local paths outside version control.
The README records the engine commit used for the latest build and tests. Update it
when testing against a newer engine.

The engine never depends on the game. Anything the game needs from the engine is first recorded as a
proposal in the engine's repository (`docs/proposals/`, under its documentation policy,
`docs/governance/documentation-policy.md`), and only then built there.

## Build and test

Use the SDK build and test commands in README.md. The project starts with an empty
bench. Open the calculator through the Examples tab. See GUIDE.md for player controls,
starter/README.md for generated inputs and COMPONENTS.md for the catalog.
Use an isolated `PIXIE_USER_DATA` directory when verifying saves. Do not overwrite
or remove personal examples, `examples/saves/` or `examples/templates/`.
Keep shared assets unmodified. Build products stay in `build/` and `bin/`.

## Commits

Each commit is one kind: `(feat)` for the game, `(docs)` for documentation alone, with a short
subject and a body that says what changed. No `Co-Authored-By` or any other AI attribution line.
