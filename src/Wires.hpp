#pragma once

#include "Pieces.hpp"

#include "pixie/runtime/Entity.hpp"

#include <entt/entity/entity.hpp>

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace pixie {
class ComponentTypes;
class World;
}

// A wire from a piece's output to one of another piece's inputs, through the bends the player
// clicked. Its entity also has a Transform2D at the origin and a Path, which draws it: the Path's
// points are the route, made again from the ends and the bends whenever a piece moves. Saved with
// the scene.
struct Wire {
    entt::entity from = entt::null;
    entt::entity to = entt::null;
    int toPin = 0;
    std::vector<pxPoint> bends;
    // Which output of `from`, from 0 at the first; most pieces have one.
    int fromPin = 0;
};

// A wire's signal while the game runs; not saved. A change of the output (`sent`) travels from the
// wire's start; ahead of the front, the wire still carries what had arrived at its input.
struct WireState {
    bool sent = false;
    bool arrived = false;
    // How far the change has come, 0 to 1 of the wire's length.
    double front = 1.0;
};

// Why a wire cannot be made.
enum class WireProblem {
    None,
    FromInput,
    ToItself,
    NoSuchInput,
    InputTaken,
    Crosses,
};

// What the game says about a problem.
std::string_view Explain(WireProblem problem);

// How far a route runs straight out of a pin before it turns, in world units.
inline constexpr double kLead = 16.0;

// The route of a wire: out of `from` along its pin, through `bends` in horizontal and vertical runs,
// and into `to` along its pin. Repeated and straight-through points are dropped.
std::vector<pxPoint> RouteWire(const Pin& from, std::span<const pxPoint> bends, const Pin& to);
// A route that ends at a point instead of a pin, as the wire being drawn follows the cursor.
std::vector<pxPoint> RouteToPoint(const Pin& from, std::span<const pxPoint> bends, pxPoint end);

// Whether two polylines cross, touch, or overlap anywhere.
bool PolylinesTouch(std::span<const pxPoint> a, std::span<const pxPoint> b);

// The pins of a piece entity, from its Piece and Transform2D; nothing for an entity that is not one.
std::optional<PieceGeometry> GeometryOf(pixie::Entity piece);

// Whether a wire from `from`'s output to input `toPin` of `to`, along `route`, may be made. Wires from
// the same output may meet; any other wire may not be touched. `ignore` is a wire left out, as one
// being routed again.
WireProblem CheckWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin,
                      std::span<const pxPoint> route, pixie::Entity ignore = {}, int fromPin = 0);

// Makes a wire entity, in the scene, routed through `bends`; its signal starts at the output's value.
pixie::Entity CreateWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin, std::vector<pxPoint> bends,
                         int fromPin = 0);

// Routes a wire again from its ends and bends; false when an end is gone or has no such pin.
bool RouteAgain(pixie::World& world, pixie::Entity wire);
// Routes again every wire that starts or ends at `piece`.
void RouteWiresOf(pixie::World& world, pixie::Entity piece);
// Routes every wire again; with `removeBroken`, destroys those whose ends are gone, which are
// otherwise left as they were. Without `inside`, only the wires at the top: those inside chips keep
// their routes in their chips' content space, where nothing moves.
void RouteAllWires(pixie::World& world, bool removeBroken, bool inside = true);

// The wires that start or end at `piece`, and the one that feeds its input `pin`, if any.
std::vector<pixie::Entity> WiresOf(pixie::World& world, pixie::Entity piece);
pixie::Entity WireInto(pixie::World& world, pixie::Entity piece, int pin);

// Destroys `wire`, marking the piece it fed to evaluate again.
void RemoveWire(pixie::World& world, pixie::Entity wire);
// Removes bend `index` of `wire` and routes it again through the others, without checking the wiring
// rules, as a moved piece routes its wires; false when there is no such bend.
bool RemoveBend(pixie::World& world, pixie::Entity wire, std::size_t index);
// Destroys `piece` and its wires, marking the pieces those wires fed to evaluate again.
void RemovePiece(pixie::World& world, pixie::Entity piece);
// Destroys the wires into inputs of `piece` numbered `first` or higher, as when it loses inputs.
void RemoveWiresFrom(pixie::World& world, pixie::Entity piece, int first);

// Describes Wire for tools and scenes.
void DescribeWire(pixie::ComponentTypes& types);
