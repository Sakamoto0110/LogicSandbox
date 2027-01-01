# Circuit telemetry and chip progression

The player shows circuit telemetry beneath the simulation controls. F4 hides or shows it. F3 and
F3+C belong to the engine's general CPU metric display and native command bar. New clicks on
the visible surface do not reach the circuit; an existing drag retains its owner across it.

The panel reports rendered frame frequency, pieces/wires/chips, maximum chip depth, dirty pieces,
moving wires, pending wire events, logical steps, simulated circuit time, simulation CPU, update
CPU, overlay CPU, and observer CPU. Population and pending-state samples refresh at 2 Hz. The CPU
mean is the arithmetic sample mean from the engine's collector; the peak and logical counters
accumulate for the current World/session. Hiding the circuit panel does not disable collection.
The engine owns timing/aggregation/CSV export; circuit population sampling stays in this game and
runs at 2 Hz from updates, including headless updates. `--telemetry off` or the native command
`-telemetry false` disables collection; existing values remain visible with an off label.
Logical step counters still advance. Pending wire events exclude private sealed-chip output queues; the overall
settled indicator additionally checks ChipsSettled. Brief activity can occur between samples.

Overlay CPU measures the game's DrawOverlay work, including routing and placement; it is not GPU
time or the complete engine rendering cost. FPS is measured from DrawScreen calls, not inferred
from fixed simulation delta. Headless progression reports do not claim FPS. Observer sampling is
timed separately from simulation. Telemetry does not change signal scheduling or serialization.

`logic-progress <output-root> <stage>` builds and verifies one stage. The stages are `adder-4`,
`adder-8`, `adder-16`, `adder-32`, and `calculator`. Run them in that order. Four bits uses four full
adders; subsequent adders use two portable chips from the preceding stage. Source assembly reuses
the existing real-component builders. Each adder then passes through UI input for Build, rectangular
selection, Finish, Create new, and naming. Published boxes are compacted to fit their interfaces.
The calculator uses its existing device builder to retain its face and stateful circuit.

Every stage writes a self-contained chip, demo scene, JSON report, and JSONL events. Four-bit testing
covers all 512 A/B/carry combinations. Larger widths cover zero, overflow, carry chains of every
length, and 64 deterministic varied input pairs. All adder arithmetic runs after portable reload.
Calculator verification loads the standalone portable chip into a fresh World, initializes runtime
state on its first step, clears it, enters
123 and 456789, and checks addition and subtraction. The interface lookup is restricted to the
calculator's direct level, avoiding identically named ports in nested chips.

A later stage requires the previous passed receipt and verifies its artifact and dependency
template with FNV-1a 64-bit fingerprints (integrity checks, not cryptographic signatures). Existing
receipts are never overwritten by the runner. Failed attempts remain in their original directories.
A saved portable calculator may be copied to a fresh checkpoint directory to resume its reload
verification without rebuilding all dependencies. Copy the preceding passed receipts, artifacts,
and matching adder templates too; the runner verifies their fingerprints before continuing.

After all stages pass, `logic-progress <output-root> export` creates uniquely named `progression`
chip packages and adder demos under `exports/bundles`. Export checks the completed receipts first.
These files can be added to the player's bundles shelf without replacing existing circuits.
`logic-progress <output-root> verify-export` checks the exported manifest, opens all nine packages,
and runs the four adder demos before they are installed.

Headless Rig telemetry defaults off so a diagnostic overlay does not alter existing gesture
fixtures. Telemetry fixtures explicitly enable it and compare pending pulses and outputs against
an unobserved circuit, test click ownership, toggle F4, and retain an active drag across the overlay.
Additional checks ensure hiding the panel keeps engine collection and headless gauges active.
These tests and the progression runner are author verification, not independent acceptance.
