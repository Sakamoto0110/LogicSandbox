# Starter circuits

The [catalog](../COMPONENTS.md) uses the checked-in JSON files at runtime. Keep this directory
next to the project, including all subdirectories. A player does not need the authoring tools.

- `chips/` holds the reusable catalog chips and their dependencies. The half adder contains
  XOR and AND gates. The full adder combines two half adders and an OR gate.
- `circuits/` holds ten small interactive lessons. Open them through **C → Examples**.
- The two processor examples generate a wired bench from `chips/teaching cpu.json` and
  `chips/pipeline lab.json`. The same definitions are available in **Advanced → Systems**.
  See the [processor lab](../PROCESSOR.md) for their controls and expected results.
- `bundles/calculator.json` carries the modular calculator with all of its dependencies.
  Only choosing that example loads it into the workbench.

The personal library is independent. CMake embeds the half adder and full adder for the
first creation of a player's `saves-v2` library. An existing library is never reseeded.
Opening an example does not write or replace personal saves.

## Authoring

The `logic-lessons` tool builds the introductory examples and chips. Use a separate output
folder to review them. `tools/catalog.py` generates the additional chip definitions, catalog
entries and component reference. Its `tools/instructions.py` module generates the 48 instruction
components, two example systems and the program ROM. Run the game tests before shipping changes.
`CatalogTests.cpp`, `ComponentTests.cpp` and `ProcessorTests.cpp` exercise the live circuits and their saved forms.
See the [player guide](../GUIDE.md) for the experiments and the [handbook](../output/pdf/LogicSandbox-Handbook.pdf)
for the pin connections.
