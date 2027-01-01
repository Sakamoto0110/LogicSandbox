# Engine telemetry integration

Date: 2026-10-22. Author implementation/verification, uncommitted. This actively developed sandbox
is the consumer replacing the earlier game version; the older checkout was preserved.

The game now consumes PixieEngine's `pixie/Telemetry.hpp`. The engine owns scoped CPU timing,
arithmetic aggregation, metric handles, snapshots and CSV export. Each World owns one collector;
the game registers `circuit.simulation`, `circuit.update`, `circuit.overlay`, `circuit.observer`,
an exact collected-step counter and population/state gauges. No circuit types moved into the engine.

The local `TelemetryScope` and exponential moving-average implementation were removed. Existing
game diagnostics read stable const references to the collector's timing stats. Population sampling
remains game code, at 2 Hz from updates including headless runs. Hiding detail does not stop timing
or sampling. Logical circuit counters/time continue even with engine collection disabled.

## Controls and semantics

- F3 shows the native engine's rates and CPU metrics; F3+C opens its command bar.
- F4 toggles circuit detail and its existing new-click ownership. Existing drags keep their owner.
- `--telemetry on|off` and `-telemetry true|false` override native-host and exposed-World collection.
- Without an override, this game enables its own collector. The generic native host starts its own
  collector disabled. Hiding either display does not change collection.
- Disabled collection retains previous metric values and is labeled off. Scope samples spanning a
  reset or collection transition are discarded. Timings are inclusive; nested numbers overlap.
- Engine snapshots/CSV work without the native HUD. Native display refreshes at 2 Hz, so sampled
  gauges lag immediate logical values. CPU submission time is not GPU execution time.

No input-to-output contract, gate evaluation, sealed-chip traversal, signal delay or pending event
representation was changed. The collector is runtime state and is not part of saved circuits.

## Verification

Release player, game library/C API, shot/progression/board/modular tools and tests built against
engine base `2365251e7ea50fe730e937c03bdd404f46a86f40` plus its uncommitted telemetry/debug work.
The full game suite passed **151 tests** after fixing test-only save-fixture pollution: the expansion
fixture now writes to a private subdirectory rather than leaving extra library templates for later
tests. Four focused telemetry tests also passed with the final linked adapter. The test harness's
registered total under a filter is not an executed-test count.

Tests compare pending pulses and outputs with collection enabled/disabled, verify hidden-panel
collection and headless gauges, reserve F3 for the host, and retain click/drag behavior on F4 detail.
The native fixture explicitly loaded the modular calculator: 65,944 pieces and 98,018 wires. Its
engine HUD and game detail were inspected together, and its World exported 19 metrics.
All **15 original player save files** retained their SHA-256 hashes; no files were added.

Engine Debug/Release builds, the full engine CTest configurations, editor build, neutral sample,
failure-sensitive aggregation checks and isolated scope-overhead measurements are recorded in the
engine's PIXIE-TODO-040 completion evidence. This game run is visual/integration evidence, not a
paired FPS improvement measurement. Hardware/build and machine-local logs are retained separately.

No commits, pushes or independent acceptance are implied. Lighting, audio, movement/collision,
path caching and presentation infrastructure remain separate work.
