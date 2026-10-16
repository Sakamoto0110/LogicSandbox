#pragma once

#include "pixie/runtime/Entity.hpp"
#include "pixie/runtime/Transform2D.hpp"

#include <pixie/pxPoint.hpp>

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
// Their World transforms follow the chip's (PlaceContents), at the content's scale, so the engine
// draws them inside the box; they are hidden while the chip is closed on screen. Chips nest.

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
    // Whether it shows now: its chip is open on screen. Not saved.
    bool shown = false;
};

// A chip's own data, beside its Piece. Saved with the scene.
struct Chip {
    // The template it was placed from.
    std::string name;
    // The scale its content is drawn at, so that it fits the box.
    double contentScale = 1.0;
};

// A chip opens when its body is at least this many view pixels tall and its content is drawn at
// least this large (a piece inside at 0.3 of its size or more), so a box shows only its name and pins
// until the zoom makes what is inside it readable.
inline constexpr double kChipOpenPixels = 160.0;
inline constexpr double kChipOpenContentScale = 0.3;

// Whether `chip` is open on screen at `zoom`: its content shows through its box.
bool ChipOpen(pixie::Entity chip, double zoom);

// Describes Inside and Chip for tools and scenes.
void DescribeChips(pixie::ComponentTypes& types);

// `inner` placed in the space `outer` maps to the World: moved, turned, and scaled with it. Scales are
// uniform in size, mirrored or not, as every piece's is.
pixie::Transform2D Compose(const pixie::Transform2D& outer, const pixie::Transform2D& inner);
// An inner entity's transform in its chip's content space.
pixie::Transform2D LocalTransform(const Inside& inside);
// Where a chip's content space lies in the World.
pixie::Transform2D ContentTransform(pixie::Entity chip);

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
pixie::Entity MakeChip(pixie::World& world, std::span<const pixie::Entity> entities, std::string name, pxPoint at);

// Puts every chip's content where its chip is, at its scale, and shows the content of chips open on
// screen through `camera` (none: all closed), hiding the rest. Run before drawing.
void PlaceContents(pixie::World& world, const pixie::Camera2D* camera);

// Takes `chip` apart: its content comes out at full size around the chip's place, its outside wires
// end at its ports (a source or a lamp that was a port becomes an In or Out port), and the chip goes.
// Returns the pieces that came out.
std::vector<pixie::Entity> ExplodeChip(pixie::World& world, pixie::Entity chip);

// Destroys `chip` with everything inside it.
void DestroyChip(pixie::World& world, pixie::Entity chip);
