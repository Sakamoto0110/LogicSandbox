# Modular calculator

The new `modular calculator` whole-circuit save separates the existing controls from the logic.
It does not overwrite the progression calculator.

- Pinpad, AC, SUB and compute are ordinary top-level simulated components.
- `calculator core` has 16 input pins (13 pinpad outputs plus the three controls) and 149 BCD/sign output pins.
- Four display modules each contain the original BCD-to-segment converter, numeric display and real input ports. Their gears expose their local converter and wiring.
- The core contains the existing encoder, control, registers, arithmetic, binary-to-BCD conversion and routing pieces. Its gear reveals the circuit; double-click opens inspection.
- The folded core alternates module orientation, rotates bus adapters horizontally, and packs bit indicators into banks. The display converters rotate their outputs toward the display inputs.

The controls drive the actual chip inputs and display modules consume the actual chip outputs.
No numeric-panel command forwarding or behavioral replacement is involved. New chip boundaries
introduce normal port/wire propagation; this is not a claim of unchanged port-level timing.

## Rebuilding the new save

```
logic-modular <source-calculator-package> <new-output-package>
```

The tool refuses an existing output and uses private user data. It retains the original direct-level
entities and wires, repartitions the four controls and BCD/display pairs, adds explicit boundary
ports, and traces all 1,001 original direct-level connections through the added boundaries. It then
routes the physical levels, writes a self-contained whole-circuit package, reloads it into a fresh
world, and operates it with mouse input through the game path. The arithmetic checks type 123 and
456789, then verify addition (456912) and subtraction (-456666). The JSON receipt records results
and component/connection counts.

The full original circuit remains simulated: 65,944 pieces, 98,018 wires and 2,308 chips. The extra
314 ports and 314 wires implement the new boundaries; the net four additional chip containers group
the modules. The full original 148-test suite and the seven focused physical-board tests pass,
including routing rotated components whose docked wall ports lie beyond the component footprint.

## Splitter presentation

Splitter channels remain electrically independent. Their colored channel rings now scale with the
actual component and are omitted when their base spacing is too small to distinguish. They no
longer retain overlapping five-pixel rings on a miniature component. Pin endpoints and routing
are unaffected.

Home frames all top-level components when several display boards are present. Loading a whole
circuit frames its actual top-level components as well. Display module titles sit above their
boundary so that the names do not cover the numeric segments.

Expanding a display board temporarily makes room among its direct neighbours, with clearance for
connector leads. External wires that would cross a component body take a temporary detour, and
their ends follow the expanded board's pins. Collapsing restores the compact positions and authored
routes, while keeping any clearance needed by other boards still open. Displacements and detours
are runtime presentation data; library saves retain the authored positions and wire bends. Signal
values, pending events and electrical endpoints are unchanged by the gear interaction.
