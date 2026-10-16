#pragma once

#include "pixie/runtime/Entity.hpp"

#include <pixie/math/pxVec.hpp>
#include <pixie/pxColorRgba.hpp>
#include <pixie/pxPoint.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pixie {
class ComponentTypes;
struct Transform2D;
}

// What a piece is. The gates come first, in the order of their truth tables below; kinds are only
// ever added at the end, since scenes save them by name and the editor lists them in this order.
enum class PieceKind {
    And,
    Or,
    Not,
    Xor,
    Nand,
    Nor,
    Xnor,
    Buf,
    Power,
    Lamp,
    Relay,
    // A port: one input and one output, labelled. Its output is its input when it is wired, else its
    // switch; inside a chip it is one of the chip's inputs.
    In,
    // A port: its output follows its input, and it lights when high; inside a chip it is one of the
    // chip's outputs.
    Out,
    // One output that flips every `period` seconds while it runs.
    Clock,
    // A placed template: a box whose pins are the ports of the circuit inside it (see Chips.hpp).
    Chip,
};

inline constexpr int kPieceKindCount = 15;

// A piece of a circuit, on an entity with a Transform2D, and a Sprite (a Shape for a relay) when the
// engine draws it; ports, clocks, and chips are drawn by the game. Saved with the scene.
struct Piece {
    PieceKind kind = PieceKind::And;
    // How many input pins a gate has, 1 to 4; NOT, BUF, the lamp, the relay, and the ports have one,
    // the power source and the clock none, a chip one per input port inside it.
    int inputs = 2;
    // A power source's or an In port's switch; whether a clock runs.
    bool on = true;
    // A name shown beside it; a chip's pins take their ports' labels.
    std::string label;
    // A clock's half period: how long its output stays at 0 or at 1, in seconds.
    double period = 0.5;
    // A chip's outputs, one per output port inside it.
    int outputs = 1;
};

// What a piece does while the game runs; not saved. Its outputs (a lamp's one value is whether it is
// lit), and a clock's level and time since it last flipped.
struct PieceState {
    std::vector<bool> outputs;
    // An input changed in an earlier step: the piece evaluates in the next.
    bool dirty = true;
    bool level = false;
    double elapsed = 0.0;
};

// Whether a piece is one of a chip's inputs (a power source or an In port) or outputs (a lamp or an
// Out port) when it lies inside one; and whether the game draws it as a box (ports, clocks, chips).
bool IsInputPort(PieceKind kind);
bool IsOutputPort(PieceKind kind);
bool IsBox(PieceKind kind);

// The names the editor shows for PieceKind, in its order.
std::vector<std::string> PieceKindNames();
// "AND", "power source", ...: what the hotbar calls a piece.
std::string_view DisplayName(PieceKind kind);
bool IsGate(PieceKind kind);

// The inputs a piece of `kind` has when it asks for `requested`: 1 to 4 for the gates with several,
// 1 for NOT, BUF, the lamp, the relay, and the ports, 0 for a power source and a clock, as many as
// asked for a chip.
int InputCount(PieceKind kind, int requested);
// How many output pins a piece has: none for a lamp, a chip's `outputs`, else one.
int OutputCount(const Piece& piece);

// A gate's output for its inputs; a lamp, a relay, and an Out port give their one input, a power
// source its switch. Missing inputs read 0. Ports that read their switch, clocks, and chips are
// evaluated by the signals' step.
bool Evaluate(const Piece& piece, const std::vector<bool>& inputs);

// The sprite's name in gates.json ("and", "power-on", "lamp-off"); empty for a relay, which is a
// Shape.
std::string SpriteName(const Piece& piece, bool lit);
// The image a piece shows in the world (the 256-pixel sprite), and in the hotbar at `size` pixels.
std::string WorldImage(const Piece& piece, bool lit);
std::string IconImage(PieceKind kind, int size);

// A pin as the game draws and wires it: where it meets the body, where its stub ends (wires start
// and end there), and which way it points, away from the body, as a unit vector.
struct Pin {
    pxPoint base;
    pxPoint end;
    pxVec2 out{1.0, 0.0};
};

// Where a piece's pins and body are in the World.
struct PieceGeometry {
    std::vector<Pin> inputs;
    std::vector<Pin> outputs;
    // Output pin `index`, if the piece has it.
    std::optional<Pin> Output(std::size_t index = 0) const {
        return index < outputs.size() ? std::optional<Pin>(outputs[index]) : std::nullopt;
    }
    // The body's corners, clockwise from its top-left before turning.
    std::array<pxPoint, 4> body{};
    pxPoint center;
};

// The geometry of a piece of `piece`'s kind and inputs at `transform`: the anchors of gates.json for
// sprites, turned and mirrored through SpritePoint; a relay's from its circle; a box's from its
// rectangle (BoxHalfSize), inputs on its left and outputs on its right, kPinPitch apart.
PieceGeometry GeometryOf(const Piece& piece, const pixie::Transform2D& transform);

// Whether `point` lies on the piece's body.
bool BodyContains(const Piece& piece, const pixie::Transform2D& transform, pxPoint point);

// A new piece at `at`, in the scene: a Transform2D, the Piece, and its look.
pixie::Entity CreatePiece(pixie::World& world, PieceKind kind, pxPoint at);
// Sets a piece's Sprite (or Shape) to show its kind and state.
void UpdateLook(pixie::Entity piece, bool lit);

// Describes Piece for tools and scenes.
void DescribePiece(pixie::ComponentTypes& types);

// Half the size of a box (a port, a clock, or a chip) before its transform's scale, in world units.
pxVec2 BoxHalfSize(const Piece& piece);
inline constexpr double kPinPitch = 24.0;
inline constexpr double kChipHalfWidth = 60.0;

// How large a piece is drawn: the 256-pixel sprites scaled to kPieceSize world units.
inline constexpr double kSpritePixels = 256.0;
inline constexpr double kPieceSize = 64.0;
// How far a pin's stub reaches out of the body, and a relay's radius, in world units.
inline constexpr double kStub = 10.0;
inline constexpr double kRelayRadius = 8.0;

// The colors of the game: a signal at 0 and at 1, and a piece's body.
inline constexpr pxColorRgba kLow{92, 104, 128};
inline constexpr pxColorRgba kHigh{255, 210, 74};
inline constexpr pxColorRgba kBody{222, 228, 240};
