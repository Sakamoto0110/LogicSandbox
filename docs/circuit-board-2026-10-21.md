# Physical calculator circuit board

The progression calculator is operated through its actual Pinpad, Button, and Power entities.
Displays consume the existing segment wires. No overlay forwards operands or calculation commands.
The normal player panel exposes simulation controls only; numeric diagnostics remain an explicit
opt-in API for existing tests and diagnostic callers.

## Presentation and navigation

`Chip.board` shows real controls at their saved transforms without device-face remapping. The backend
starts hidden. The gear expands the boundary and reveals it; another click restores the compact
control boundary. Transforms of controls, pin identities, and simulation state remain unchanged.
It preserves `Chip.device` and the electrical graph. Board roots retain their authored content
center, dimensions, and scale in portable packages. Existing packages without `board` keep their
previous presentation.

The calculator layout places entry, stored operands, result, and controls together, with the
encoder, registers, arithmetic, and display conversion blocks below them. Pinpad outputs occupy
its right edge; display segment inputs occupy the bottom edge of each compact display. Those
positions drive geometry, drawing, hit testing, and wire routing. Connections remain ordinary
wires. A collapsed board shows wires only when both endpoints are visible controls; no proxy
controls or synthetic electrical connections are created. Dense component-level wiring needs zooming.

Home frames all direct components when revealed; End frames the actual controls and displays.
Framing never exposes hidden contents. The board gear toggles the backend. Ordinary nested chips retain their existing reveal and inspection behavior.

## Reproducible conversion and validation

Build `logic-board`, then run:

```
logic-board <source-calculator-package> <new-board-package>
```

The converter refuses an existing output and uses a private user-data directory. It compares all
piece IDs, logic kinds, values, pin counts, parent/port identities, and electrical wire endpoints
before and after layout. It saves the board, reloads it into a fresh world, disables numeric
forwarding, and sends mouse gestures through the game input path. The sequence clears the circuit,
presses 123, OK, 456789, OK, compute, SUB, and compute. Expected results are 456912 and -456666.
The adjacent JSON report records observed operands/results, mouse coordinates, counts, and status.

Focused `CircuitBoard` tests cover real transforms, physical connector endpoints, unchanged pending
signal state, physical control gestures, portable reload, navigation, and the player panel default.
The complete existing suite remains applicable to the original simulation and legacy packages.

## Compact layout and presentation cost

The calculator's functional blocks use explicit physical wall-pin positions and compact boxes.
Bus adapters also use compact geometry. Arithmetic and decoder definitions retain their original
logic; the package still contains the same instances and connections. Shared-grid orthogonal
routing keeps authored bends outside component bodies with clearance. The conversion report
counts intersections with unrelated chip bodies and records the board footprint.

`PresentedInside` is runtime membership maintained by chip placement, excluded from persistence.
UI hit testing, labels, drawing passes, and editable junction discovery iterate top-level entities
and this visible membership instead of repeatedly visiting every hidden descendant. Exploded
entities are filtered against current parent membership; destruction removes their runtime tags.
Visibility has no role in signal scheduling. Revealing, hiding, entering, and leaving chips continue
to update their actual sprite/path visibility and physical geometry.

The local before/after native measurements use the same window, uncapped rendering, telemetry,
calculator inputs, and a warm-up period. Results are recorded with the review artifacts; they are
observations on this machine, not an FPS guarantee. Separate closed and revealed runs distinguish
presentation optimization from simply hiding the backend.

## Local verification receipt (2026-10-21)

- Full suite: 148 tests, zero failed checks; focused board reload/navigation checks also pass on the final build.
- Portable reload and physical mouse input: A=123, B=456789; addition=456912, subtraction=-456666.
- All 65,626 pieces, 97,704 wires, and 2,304 chips remain; the electrical graph is unchanged.
- Direct component footprint: 4,998.42 x 5,516.40 -> 3,284.32 x 3,206.00 authored units (61.81% smaller area).
- Geometry intersection check: 78 -> 0 wire intersections with unrelated chip bodies.
- Reveal/hide retains the calculated result; the checked pinpad position differs by less than 1e-7 authored units.
- Packages saved while revealed reopen with the compact control boundary and hidden backend.

| Native case | FPS | Overlay CPU ms | Simulation batch CPU ms |
| --- | ---: | ---: | ---: |
| Previous build, previous board, controls framing | 44.85 | 10.09 | 1.21 |
| Optimized presentation, same previous board and framing, backend revealed | 91.83 | 4.40 | 1.16 |
| Compact board, backend hidden | 100.97 | 4.22 | 1.26 |
| Compact board, complete circuit framing, backend revealed | 75.14 | 4.77 | 1.19 |

These runs used 1280 x 720, VSync off, uncapped rendering, telemetry enabled, a settled calculator,
and a warm-up. The same-board comparison isolates the presentation traversal change from hiding
or rearranging components. The complete-circuit view draws more components within the viewport.
These short local observations do not establish universal or maximum FPS.
