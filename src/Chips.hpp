#pragma once

#include "Pieces.hpp"

#include "pixie/runtime/Entity.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <pixie/pxPoint.hpp>
#include <pixie/pxRect.hpp>

#include <type_traits>
#include <span>
#include <string>
#include <vector>

namespace pixie {
class Camera2D;
class ComponentTypes;
class World;
}

// Chips: a placed template is a box (a Piece of kind Chip) whose pins are the ports of the circuit
// inside it. That circuit's pieces and wires stay entities, each with an Inside naming its chip and
// keeping its transform in the chip's content space: the template's coordinates, its middle at 0, 0.
// Their World transforms follow the chip's (PlaceContents), at the content's scale, inside the box;
// a chip is sealed, so they are hidden until its gear reveals them there, or in the inside view of
// their chip (ViewChip). Chips nest.

// A piece or a wire inside a chip. Saved with the scene.
struct Inside {
    entt::entity chip = entt::null;
    // For an input port (a power source or an In port) or an output port (a lamp or an Out port): its
    // pin on the chip, from 0 at the top; -1 for the rest.
    int port = -1;
    // Its transform in the chip's content space.
    pxPoint position;
    double rotation = 0.0;
    pxVec2 scale{1.0, 1.0};
    // On a device's face (see Chip::device): where, in the box's own space, upright at full size.
    bool face = false;
    pxPoint facePosition;
    // How much larger it is there than in the circuit (FaceScale, or a pad's share of the displays).
    double faceScale = 1.0;
    // Whether it shows now: its chip is revealed and shown, or viewed, or it is on the face of a device
    // shown; and whether it is placed on the face now. Not saved.
    bool shown = false;
    bool onFace = false;
};

// A chip's own data, beside its Piece. Saved with the scene.
struct Chip {
    // The template it was placed from.
    std::string name;
    // The scale its content is drawn at, so that it fits the box.
    double contentScale = 1.0;
    // A device: a template with interface pieces (IsInterface) at its top. Its box is its face, which
    // shows them, and its power sources as switches, at full size, live and operable, laid out by
    // kind; its circuit stays sealed behind it, and its gear reveals that in its box instead.
    bool device = false;
    // Whether its gear shows its content inside its box (not saved): still sealed, the content shows
    // the values it settled in.
    bool revealed = false;
    // Where its content was last placed, and whether shown (not saved): placing it again with nothing
    // changed is skipped. placedZoom is not used.
    bool placed = false;
    bool placedOpen = false;
    bool placedFace = false;
    double placedZoom = 0.0;
    pixie::Transform2D placedContent{};
    bool locked = true;
    // Runtime provenance for an explicit overwrite; never serialized into a chip document.
    std::string documentPath;
    // Center of the box in authored content coordinates. Independent wall edits keep content fixed.
    pxPoint contentCenter{0.0, 0.0};
    // A physical board: controls remain at their real positions while the gear hides/reveals the backend.
    bool board = false;
    // Optional editable program for an assembled ROM. Simulation uses only its gates and wires.
    std::string assembly;
};

// A chip opens when its body is at least this many view pixels tall and its content is drawn at
// least this large (a piece inside at 0.05 of its size or more), so a box shows only its name and pins
// until the zoom makes what is inside it out, and never fills the view closed and empty.
inline constexpr double kChipOpenPixels = 160.0;
inline constexpr double kChipOpenContentScale = 0.05;

// The kinds a person operates or reads, which make a template a device: the pinpad, the keypad, the
// button, the 7-segment and numeric displays, and the probe.
bool IsInterface(PieceKind kind);
// A piece's box on a device's face, before FaceScale: a display or a pinpad as tall as its digits or
// keys rather than its pins, whose wires do not show there; a switch a small box.
pxVec2 FaceHalfSize(const Piece& piece);
// How much larger a piece is on a face than in a circuit, at the least: buttons and switches, small
// among wires, are what a person aims at there. A keypad or a pinpad over displays is as wide as
// kFaceKeysShare of the widest instead.
double FaceScale(PieceKind kind);
inline constexpr double kFaceKeysShare = 1.0 / 3.0;
// Whether `point` lies on `piece` as it is drawn: on a face, its face's box; else its body.
bool OnPiece(pixie::Entity piece, pxPoint point);
// The margin around a device's face, and the band over it that holds the device's name.
inline constexpr double kFaceMargin = 32.0;
inline constexpr double kFaceBand = 64.0;

// Whether `chip`'s content shows through its box: revealed by its gear, on screen. `zoom` is not used.
bool ChipOpen(pixie::Entity chip, double zoom);

// The inside view: the player looks at one chip's content, at full size, in the template's own
// coordinates (its middle at 0, 0), and at nothing else: the rest of the circuit is hidden. Kept with
// the World. Null: the top, the circuit itself.
entt::entity ViewedChip(pixie::World& world);
void ViewChip(pixie::World& world, entt::entity chip);
// Whether an entity is on view: at the top while nothing is viewed, else right inside the viewed chip;
// and inside a revealed chip on view, and so on down.
bool OnView(pixie::Entity entity);
// Reveals `chip`'s content inside its box, or hides it again (its gear); it and the chips around it are
// placed again.
void RevealChip(pixie::World& world, pixie::Entity chip, bool revealed);

// Turns `piece`, inside a chip, a quarter clockwise (`turn`) or mirrors it, in its chip's content
// space, and the same piece (its kind, at its place around its chip's pieces' mean) in every chip of
// the same name: a chip's inside is
// its template's, in every copy. Their wires are routed again, and their chips placed again. Returns
// the pieces turned.
std::vector<pixie::Entity> TurnInside(pixie::World& world, pixie::Entity piece, bool turn);

// Gives `chip` a box `width` by `height` in its own units, at least the usual width and its pins'
// height, its content scaled again to fit it (at most full size); its wires are routed again and it is
// placed again. A device keeps its face's box: it is scaled whole instead (its transform).
void ResizeChip(pixie::World& world, pixie::Entity chip, double width, double height);

// What a chip's content covers in its content space: every piece's body, around its middle.
pxRect ContentBounds(pixie::World& world, pixie::Entity chip);

// Describes Inside and Chip for tools and scenes.
void DescribeChips(pixie::ComponentTypes& types);

// `inner` placed in the space `outer` maps to the World: moved, turned, and scaled with it. Scales are
// uniform in size, mirrored or not, as every piece's is.
pixie::Transform2D Compose(const pixie::Transform2D& outer, const pixie::Transform2D& inner);
// An inner entity's transform in its chip's content space.
pixie::Transform2D LocalTransform(const Inside& inside);

// The displayed content-space transform. Numbered ports dock at their chip's wall pins; stored
// authoring coordinates remain intact, including when the chip is exploded or viewed on its own.
pixie::Transform2D ChipLocalTransform(pixie::Entity entity);
bool OnEditableLevel(pixie::Entity entity);
pixie::Entity EditingChip(pixie::World& world);
void AttachToEditingChip(pixie::World& world, pixie::Entity entity);
void RefreshChipPorts(pixie::World& world, pixie::Entity chip);
void MoveChipPin(pixie::World& world, pixie::Entity chip, bool output, int index, pxPoint local);
// Where a chip's content space lies in the World.
pixie::Transform2D ContentTransform(pixie::Entity chip);
pxRect ChipEditorBounds(pixie::Entity chip);
void ResizeChipBounds(pixie::World& world, pixie::Entity chip, const pxRect& bounds);

// The chip an entity lies in; null for one at the top.
entt::entity ChipOf(pixie::World& world, entt::entity entity);
bool IsInside(pixie::World& world, entt::entity entity);

// A chip's ports: its input ports and output ports, by pin.
struct ChipPorts {
    std::vector<pixie::Entity> inputs;
    std::vector<pixie::Entity> outputs;
};
ChipPorts PortsOf(pixie::World& world, pixie::Entity chip);

// Every entity inside `chip`, at any depth.
std::vector<pixie::Entity> ContentsOf(pixie::World& world, pixie::Entity chip);
// `entities` and everything inside the chips among them, each once.
std::vector<pixie::Entity> WithContents(pixie::World& world, std::span<const pixie::Entity> entities);

// Makes a chip named `name` at `at` out of `entities`, a template just read: those not already inside
// a chip of the set go inside the new one, moved so that their pieces' middle is at the content's
// 0, 0; its ports are numbered top to bottom, then left to right; its box fits its pins, and its
// content is scaled to fit the box. Returns the chip.
// `place`: its content is placed at once (PlaceContents); a load making many chips places them all
// once at the end instead.
pixie::Entity MakeChip(pixie::World& world, std::span<const pixie::Entity> entities, std::string name, pxPoint at, bool place = true, bool preserveOrigin = false);

// Puts every chip's content where its chip is, at its scale, shown when the chip is revealed and
// shown itself, else hidden; the viewed chip's content goes at full size around 0, 0 instead, shown,
// and the top is hidden while a chip is viewed. Run before
// drawing; a chip placed as it is (same place, viewed or not) is left as it is. Returns whether any
// chip was placed. `camera` is kept for the callers; a sealed chip opens at no zoom.
bool PlaceContents(pixie::World& world, const pixie::Camera2D* camera);

// Takes `chip` apart: its content comes out at full size around the chip's place, its outside wires
// end at its ports (a source or a lamp that was a port becomes an In or Out port), and the chip goes.
// Returns the pieces that came out.
std::vector<pixie::Entity> ExplodeChip(pixie::World& world, pixie::Entity chip);

// Destroys `chip` with everything inside it.
void DestroyChip(pixie::World& world, pixie::Entity chip);

// Runtime presentation membership, maintained by PlaceContents; never changes simulation membership.
struct PresentedInside {};

// Temporary clearance around expanded physical boards, in the surrounding level's coordinates.
// Nested authored positions remain in Inside; root serialization subtracts this displacement.
struct BoardDisplacement {
    pxVec2 offset{0.0, 0.0};
};

// Traverse actual visible content instead of repeatedly visiting all sealed descendants for UI work.
template<class... Components, class Draw>
void EachPresented(pixie::World& world, Draw&& draw) {
    auto& registry = world.Registry();
    if constexpr (!(std::is_same_v<std::remove_const_t<Components>, Inside> || ...)) {
      if (ViewedChip(world) == entt::null) {
        for (const auto id : registry.view<Components...>(entt::exclude<Inside>)) {
            const auto e = world.Wrap(id);
            draw(e, e.Get<Components>()...);
        }
      }
    }
    for (const auto id : registry.view<Components..., const PresentedInside>()) {
        const auto e = world.Wrap(id);
        if (e.Has<Inside>() && e.Get<Inside>().shown) draw(e, e.Get<Components>()...);
    }
}
