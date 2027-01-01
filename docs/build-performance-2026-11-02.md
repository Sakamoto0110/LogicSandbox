# Release build and calculator performance

Date: 2026-11-02. Local Windows x64 Release verification; no commit or publication.

## Build freshness

The old player executable was dated October 29, while its adjacent engine DLL was dated
November 1. A failed link had left the old executable in place. This establishes stale build
artifacts, not the cause of every previously observed 30 FPS run.

The current source retains queued signal scheduling and reusable scratch storage.
The engine baseline is `ae598b612583f299271ec83f1cf089ce1aa97232`, with pre-existing local
changes. The scoped engine correction exports the existing sized/tinted `ScreenCanvas::Sprite`
overload. Its proposal is PIXIE-PROPOSAL-019. No simulation or rendering algorithm was changed
for this build repair. The consumer already uses the reorganized public headers and
`camera.MakeView()` for shape flushing.

All Release targets built. The full suite passed: 151 tests, zero failed checks, 102.22 seconds.
After adding the browser group, all five focused `LoadBrowser` tests passed, including the new
group selection/collapse test. The harness prints 152 registered tests under a filter; only
five executed in that second run.

## Calculator observations

The player's selected save is `modular calculator` in `saves-v2`, not the legacy
`calculator demo` in `saves`. These are distinct saved layouts. The modular package was dated
October 21. Rebuilding the application does not regenerate saved component positions.

The native player reopened a private copy of the modular save: 65,944 pieces and 98,018 wires.
At 1280 x 720, fastest circuit speed, wires on, no FPS cap, and VSync off, one 45-second run
produced a median of **99.6 FPS**, minimum **88.1 FPS**, and maximum **109.8 FPS**, after
discarding the first three rate samples. The remaining 21 samples averaged **60.02 UPS**.
This measurement preceded the browser grouping change; no build or test overlapped it.
It does not establish a controlled engine-version regression comparison or a VSync-on result.

An initial hidden-window shot measured 2.962 ms update and 9.250 ms drawing over 120 frames.
That shot used zoom 1, not the player's automatic framing; it is not the same benchmark.
The shot tool now preserves automatic framing when reopening unless an explicit camera is given.

## Identifiable validation copy

The local package `codex-modular-calculator.json` is a copy of the existing modular package,
with its root identity renamed to `codex: modular calculator`. Component positions and circuit
contents are retained. The Load browser groups names beginning with `codex: ` under `codex`.
This is a local validation copy, not a newly designed calculator or a bundled starter asset.
The original player's last-save selection was retained.

Local evidence is in `build/calculator-audit-2026-11-02/`: player logs, summary JSON, screenshots,
binary hashes, private save snapshots, focused test output, and original-user-data fingerprints.
The full build and CTest logs are in `build/release-rebuild.log` and `build/release-tests.log`.
All original user-data files matched their recorded hashes after creating the additional copy.
