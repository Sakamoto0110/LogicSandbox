# Wire node editing

Drag an authored wire bend directly, or select a wire to see handles at its bends and automatic
corners. An automatic corner becomes a persisted bend only after the drag threshold is crossed.
Dragging a visible junction moves a point on each participating route together. Pieces and pins
retain their normal click priority. The destination snaps to the existing 16-unit grid.

Clicks and movement below the four-pixel drag threshold leave the routes unchanged. Escape or
right click during a drag restores the captured bends. Releasing the left button commits the live
route edits. An individual selected bend remains removable with Delete.

The operation updates only Wire.bends and routed Path geometry. Source/destination entities, pin
indices, pending signal events, and signal values stay intact. Junctions retain their existing
meaning as visual meetings of independent routes. Authored bends use the existing scene and chip
document serialization. The active level must be editable; locked chip inspection cannot edit nodes.

EnsureWireBend walks the unsimplified route in order to locate an insertion slot, including where
an authored bend was removed from the rendered polyline by collinear simplification. It reuses an
existing point where possible. A drag captures insertion indices once and updates their positions
from the original mouse anchor, avoiding accumulation across frames.

JunctionTests exercises repeated node drags, fixed endpoints and unrelated bends, junction movement
across two routes with opposite signal values, scene serialization, automatic corners, click and
drag thresholds, cancellation, locked versus unlocked chip levels, and piece-body hit priority.
