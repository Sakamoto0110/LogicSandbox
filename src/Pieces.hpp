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

// What a piece is. The gates come first, in the order of their truth tables below.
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
};

inline constexpr int kPieceKindCount = 11;

// A piece of a circuit, on an entity with a Transform2D and a Sprite (a Shape for a relay). Saved
// with the scene.
struct Piece {
    PieceKind kind = PieceKind::And;
    // How many input pins a gate has, 1 to 4; NOT, BUF, the lamp, and the relay have one, the power
    // source none.
    int inputs = 2;
    // A power source's switch.
    bool on = true;
};

// What a piece does while the game runs; not saved. The output of a gate, a source, or a relay, and
// whether a lamp is lit.
struct PieceState {
    bool output = false;
    // An input changed in an earlier step: the piece evaluates in the next.
    bool dirty = true;
};

// The names the editor shows for PieceKind, in its order.
std::vector<std::string> PieceKindNames();
// "AND", "power source", ...: what the hotbar calls a piece.
std::string_view DisplayName(PieceKind kind);
bool IsGate(PieceKind kind);

// The inputs a piece of `kind` has when it asks for `requested`: 1 to 4 for the gates with several,
// 1 for NOT, BUF, the lamp, and the relay, 0 for a power source.
int InputCount(PieceKind kind, int requested);

// A gate's output for its inputs; a lamp and a relay give their one input, a power source its
// switch. Missing inputs read 0.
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
    std::optional<Pin> output;
    // The body's corners, clockwise from its top-left before turning.
    std::array<pxPoint, 4> body{};
    pxPoint center;
};

// The geometry of a piece of `piece`'s kind and inputs at `transform`: the anchors of gates.json for
// sprites, turned and mirrored through SpritePoint; a relay's from its circle.
PieceGeometry GeometryOf(const Piece& piece, const pixie::Transform2D& transform);

// Whether `point` lies on the piece's body.
bool BodyContains(const Piece& piece, const pixie::Transform2D& transform, pxPoint point);

// A new piece at `at`, in the scene: a Transform2D, the Piece, and its look.
pixie::Entity CreatePiece(pixie::World& world, PieceKind kind, pxPoint at);
// Sets a piece's Sprite (or Shape) to show its kind and state.
void UpdateLook(pixie::Entity piece, bool lit);

// Describes Piece for tools and scenes.
void DescribePiece(pixie::ComponentTypes& types);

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
