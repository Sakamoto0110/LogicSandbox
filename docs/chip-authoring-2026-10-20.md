# Chip authoring

Build chip starts an explicit rectangular selection. Its contents become a chip instance, with
In/power ports as inputs and Out/lamp ports as outputs. External wires may remain connected through
those ports. A crossing through a non-port is rejected without altering the circuit. Empty selections
and lone primitives retain the existing template validation rules.

The new chip enters an unlocked editor. Editing operates only on the viewed chip's direct level.
New pieces and wires acquire that chip's Inside component; transformations update its authoring
coordinates. Nested chips retain their own levels. The selected nested box can be resized, and its
lock opens its own editor. Locked inspection views reject editing keys. Existing explicit legacy
template transformation APIs remain available, but the UI no longer invokes them implicitly.

Numbered ports dock to their parent walls. Piece.inputPositions/outputPositions store optional
normalized perimeter coordinates; missing entries keep legacy rows. Port dragging moves the pin to
one of four edges. Geometry, routing, and docking use those same positions and inward/outward
directions. A resized wall carries its ports while preserving their positions along the wall where
space permits. New portable definitions retain port order even
when the authored coordinates and displayed wall positions have different orders.

Each editor edge resizes independently, keeping its opposite edge fixed. Corners resize two adjacent
edges. Eight square handles mark the edges and corners; free portions of the entire border are
draggable. Port bodies keep priority for moving pins. A minimum box size prevents edge inversion.
Resizing preserves authored content positions and scale, including for rotated or mirrored nested
chips. `Chip.contentCenter` records the box center in authored coordinates, so asymmetric layouts
survive scene and portable-document loading. The toolbar's Build chip button becomes Finish chip;
both Finish chip and Save open Overwrite/Create new/Cancel. A successful write locks the instance
and returns to its parent. Cancel keeps the editor open. Leaving with the trail or Esc preserves
unsaved live changes. Reopening the lock resumes them. A filename collision through Create new is
refused; it never silently replaces another file.

## Portable documents

Authoring writes the existing `logic-circuit-bundle` version 1 envelope, with root metadata
`chipDocument: true`. It holds every complete nested definition inside one JSON file. Definition
identity normalizes entity IDs and wire references and compares all persisted logic, wiring,
layout, and instance settings; generated render caches are excluded from identity. Identical
definitions share one record. Different same-named instances retain different definitions. Loading
recreates separate entities and state for every instance. Definition keys are internal references;
display names remain human-readable.

Root metadata preserves the box dimensions, wall-pin positions, content scale, and authored box center.
Nested boxes preserve their own serialized settings. `Piece.portOrder` retains interface identity
across normalization and loading. Runtime document paths are not serialized. Source dependency
files are never rewritten by portable saving. A temporary sibling file is written first; explicit
replacement preserves the previous bytes until the new file has been installed, with restoration
attempted on failure.

The simulation model is unchanged. Portable sharing is storage deduplication, not shared live
state, truth-table substitution, or a guessed propagation delay. The alternate-simulation button
discussed separately is not implemented by this authoring change.

## Verification

ChipAuthoringTests covers real selection, build, drag, port movement, naming, save choice, overwrite,
filename rejection, portable-only loading, shared-definition isolation, different same-named
definitions, full three-input truth-table equivalence, rejected/cancelled builds, external boundary
connections, independent wall/corner resizing, asymmetric portable layout round trips, rotated and
mirrored nested placement, nested editing, and source-file preservation. The existing logic,
timing, save/load, rendering geometry, and gesture suites provide regression coverage.

Native captures exercise the actual input callbacks for Build chip, the rectangular selection,
port dragging, the save modal, naming, and returning to the completed chip. These are author
verification artifacts, not independent acceptance.
