# Starter circuits

The [catalog](../COMPONENTS.md) uses the checked-in JSON files at runtime. Keep this directory
next to the project, including all subdirectories. A player does not need the authoring tools.

- `chips/` holds the reusable catalog chips and their dependencies. The half adder contains
  XOR and AND gates. The full adder combines two half adders and an OR gate.
- `circuits/` holds ten small interactive lessons. Open them through **C → Examples**.
- Two processor examples generate a wired bench from `chips/teaching cpu.json` and
  `chips/pipeline lab.json`. The same definitions are available in **Advanced → Systems**.
  See the [processor lab](../PROCESSOR.md) for their controls and expected results.
- `bundles/calculator.json` carries the modular calculator with all of its dependencies.
  Only choosing that example loads it into the workbench.
- `bundles/cpu8.json` includes the [8-bit processor](../CPU8.md), a wired program ROM,
  assembly source and all dependencies. **Program an 8-bit CPU** imports this board.
  Press **P** to change its program or define an instruction. It is independent of the 4-bit CPU.

The personal library is independent. CMake embeds the half adder and full adder for the
first creation of a player's `saves-v2` library. An existing library is never reseeded.
Opening an example does not write or replace personal saves.

## Authoring

The `logic-lessons` tool builds the introductory examples and chips. Use a separate output
folder to review them. `tools/catalog.py` generates the additional chip definitions, catalog
entries and component reference. Its `tools/instructions.py` module generates the 48 instruction
components, two example systems and the 4-bit CPU's program ROM. The `tools/cpu8.py` module
generates the 8-bit core. Build the `logic-cpu8` target and run `logic-cpu8 <fresh-directory>`
to wire the ROM and controls and create `cpu8.json`. To package a personal program, supply a
second argument pointing to its plain-text assembly file. Run the game tests before shipping changes.
`CatalogTests.cpp`, `ComponentTests.cpp`, `ProcessorTests.cpp` and `Cpu8Tests.cpp` exercise the live circuits and their saved forms.
See the [player guide](../GUIDE.md) for the experiments and the [handbook](../output/pdf/LogicSandbox-Handbook.pdf)
for the pin connections.
