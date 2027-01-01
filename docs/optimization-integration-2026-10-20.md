# Calculator performance: current-main integration and drawing work

Date: 2026-10-20. Author-run verification of this working tree; no independent acceptance,
main merge, commit, or publication is implied.

## Scope

The scheduling candidate `9e00f87236b26639753f741ac315fff2b0f5680a` was integrated onto game
main `927ab988fc8a4b5133aa49d1174ceb7ca4f77abb`, preserving wire junctions and the slow-wires
checkbox. The integration retains every signal tick, wire delay, sealed-chip algorithm, and
per-instance state. It reuses signal scratch storage, queues dirty work between consecutive
steps, rejects hidden internals before pin geometry, and limits the panel's bit search to
top-level pieces. The single-step API still reads direct dirty flags on every call.

Measurements then located substantial drawing work in `Sandbox`. The overlay now collects
shown, in-view pieces once per draw call and visits that ordered list in its existing drawing
passes. This is a temporary local list, not a persistent visibility cache. Junction queries read
the viewed chip once per query rather than once per wire. Hidden-wire mode skips the entire
bus-label pass. Junction appearance, hit-testing, and ordering are unchanged.

This delivery does not change save formats, regenerate circuits, redesign chip execution, or
extend the minimal debug console. The native player's F3/F3+C controls come from the engine.

## Build and validation baseline

Engine base: `2365251e7ea50fe730e937c03bdd404f46a86f40`, plus the uncommitted native-player
debug controls validated earlier on this date. Engine source hashes were recorded and checked;
the commit alone does not describe that working tree. The game did not change the engine.

Windows 11, x64, Visual Studio 2026/MSVC 19.51, C++20, `/W4 /WX`, static CRT, OpenGL 4.5 on
Radeon RX 7600. A consumer CMake project built the game's actual targets in isolated output
folders, with the engine's samples/tests disabled. Release player, tests, shot tool, and local
audit targets built; Debug player and tests built. No diagnostic hooks entered product sources.

The final Release suite passed all **107 tests**. Debug passed **14 executed focused tests**
covering signal batches/direct flags, short pulses, junctions, slow wires, pause, and single-step.
The test harness prints its total registered count even under `--only`; executed checks were
counted from their result lines. An initial `Paused` filter matched no tests and is excluded;
the actual `PauseAndStep` test passed.

The signal audit compared **1,394 complete per-tick states**: 1,282 small-fixture frames and
112 calculator frames. Piece outputs, dirty flags, clocks, buttons, pinpad queues/phases,
probe history, wire queues/arrival/visual state, sealed output queues, quiet state, and lamp
events matched current main. This is bounded compatibility evidence, not a proof for all
possible circuits or an equivalence between open and sealed timing models.

The fixture is an existing copied calculator: **65,146 pieces and 97,256 wires**, selected by
its saved `calculator demo` entry. Every calculator audit/shot refuses the wrong piece count.
Tests use their own temporary data; audit processes use a private 79-file save/template snapshot.
The normal shot tool intentionally does not reopen the last save, so only an evidence-only
copy enables reopening before locating the pinpad. Original saves are never used as write targets.

## Measurements

Signal-only measurements compare current main with integrated scheduling, with observation
disabled: three alternating pairs, 300 batches of 16 steps each, after initialization, with
987654321 and OK queued on the pinpad. Median batch time changed from **7.904990 ms to
0.766580 ms**, a **90.30% reduction**. No compilation or test run overlapped these timings.

Before the additional drawing changes, the closed-calculator shot measured about 2.53 ms for
the complete update and 20.59 ms for drawing. A separate instrumented copy located about
13 ms in the game's overlay and 5 ms in its screen interface. Its finer overlay measurements
identified repeated piece passes and per-wire viewed-level lookup as worthwhile targets.
These profiling copies are diagnostic inputs only; the shipped player contains neither them
nor their logging.

Final native-player medians were **17.5 to 65.0 FPS with VSync off**, and **18.6 to 62.55 FPS with
VSync requested**, with about 60 UPS in both versions. Each case used one 10-second run at
1280 x 720, uncapped, default wires on and fastest circuit speed, omitting its first three rate
samples. These are local paired observations, not a universal FPS guarantee.

The closed-calculator shot, with wires off, changed from **9.919 to 2.527 ms update** and
**30.273 to 13.584 ms draw**. Inside view changed from 9.587/30.919 to 2.458/17.260 ms; revealed
view from 10.274/31.145 to 2.456/15.837 ms (update/draw). Each measurement covers 120 frames
after ten seconds of simulation with `C123K45K+=` entered. Drawing includes submission and
`glFinish`, not only CPU preparation. All three final PNG pairs were byte-identical; the inspected
closed image showed the calculator loaded with result 168.

All 79 private input files and all 79 original player save/template files retained their recorded
hashes. Final image comparison, input fingerprints, source/binary hashes, and detailed logs are
recorded in the machine-local report `logicsandbox-optimizations-2026-10-20/REPORT.md`.
Timing results describe this machine, fixture, build, viewport, and input sequence; a lower
signal time alone does not guarantee the same proportional FPS improvement.

## Next work

The Load browser still needs a bounded scrolling viewport, matching hit-testing/input capture,
and clearer entry descriptions. Compact chip execution first needs an explicit input/output
timing contract and tests for unequal paths, pulses, nested chips, feedback, and memory.
Calculator interior layout remains separate from these behavior-preserving optimizations.
