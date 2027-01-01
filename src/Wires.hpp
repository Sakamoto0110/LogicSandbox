#pragma once

#include "Pieces.hpp"

#include "pixie/runtime/Entity.hpp"

#include <entt/entity/entity.hpp>

#include <cstdint>
#include <deque>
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

// Temporary detours around revealed boards, in the wire's routing space. Never serialized.
// Keep the authored bends so a subsequent player edit invalidates the detour.
struct BoardWireRoute {
    std::vector<pxPoint> bends;
    std::vector<pxPoint> authoredBends;
};

// A wire's signal while the game runs; not saved. Each change of the output travels from the wire's
// start at the signal's speed, in order, none overtaking another, so a pulse shorter than the wire
// still arrives whole; ahead of the farthest one, the wire still carries what had arrived at its
// input.
// A value is the bits the wire carries, bit 0 the first: one for a wire, N for a bus.
struct WireState {
    // The last value sent, and the last that arrived.
    std::uint64_t sent = 0;
    std::uint64_t arrived = 0;
    // How far the newest change has come, 0 to 1 of the wire's length; 1 when none is on its way.
    double front = 1.0;
    // Whether its Path already shows it (nothing on its way since it was drawn).
    bool shown = false;
    // The changes on their way, the farthest along first: each its value and how far it has come.
    struct Change {
        std::uint64_t value = 0;
        double at = 0.0;
    };
    std::deque<Change> pending;
};

// The bits a wire carries: 1, or a bus's N.
int WireLanes(pixie::World& world, const Wire& wire);
// The value an output's lanes have now, bit 0 the first.
std::uint64_t LanesValue(const std::vector<bool>& outputs, Lanes lanes);

// Why a wire cannot be made.
enum class WireProblem {
    None,
    FromInput,
    ToItself,
    NoSuchInput,
    InputTaken,
    // A bus to a pin of another width, or a wire to a bus's pin.
    Width,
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

// Where two polylines meet: each point where they cross or touch, and the two ends of each stretch
// they run along together; each point once.
std::vector<pxPoint> PolylineContacts(std::span<const pxPoint> a, std::span<const pxPoint> b);

// A wire's route in the World: its path's points through its transform, corners not rounded.
std::vector<pxPoint> WireLine(pixie::Entity wire);

// A point where wires meet: they cross there, or one stretch they run along together starts or ends
// there. It is only drawn: it joins nothing, each wire keeps its own signal.
struct Junction {
    pxPoint at;
    // Two or more, in the order they were given.
    std::vector<pixie::Entity> wires;
};

// The junctions among `wires` (as they lie in the World, WireLine): wires from the same output, which
// carry the same signal and meet at its pin, make none. Points closer than kJunctionMerge world units
// are one junction, holding every wire that meets there.
std::vector<Junction> FindJunctions(std::span<const pixie::Entity> wires);
inline constexpr double kJunctionMerge = 0.01;

// The pins of a piece entity, from its Piece and Transform2D; nothing for an entity that is not one.
std::optional<PieceGeometry> GeometryOf(pixie::Entity piece);

// Whether a wire from `from`'s output to input `toPin` of `to`, along `route`, may be made: it starts
// at an output, does not feed its own piece, takes a free input of its width. It may cross or run
// along other wires; where it does, a junction is drawn (FindJunctions), joining nothing. `ignore` is
// a wire left out, as one being routed again. `route` is no longer checked.
WireProblem CheckWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin,
                      std::span<const pxPoint> route, pixie::Entity ignore = {}, int fromPin = 0);

// Makes a wire entity, in the scene, routed through `bends`; its signal starts at the output's value.
pixie::Entity CreateWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin, std::vector<pxPoint> bends,
                         int fromPin = 0);

// Routes a wire again from its ends and bends; false when an end is gone or has no such pin.
bool RouteAgain(pixie::World& world, pixie::Entity wire);

// Reuses a bend at this route point, or inserts one in route order. No endpoints are changed.
std::optional<std::size_t> EnsureWireBend(pixie::World& world, pixie::Entity wire, pxPoint at);
// Routes again every wire that starts or ends at `piece`.
void RouteWiresOf(pixie::World& world, pixie::Entity piece);
// Routes every wire again; with `removeBroken`, destroys those whose ends are gone, which are
// otherwise left as they were. Without `inside`, only the wires at the top: those inside chips keep
// their routes in their chips' content space, where nothing moves.
void RouteAllWires(pixie::World& world, bool removeBroken, bool inside = true);

// The wires that start or end at `piece`, and the one that feeds its input `pin`, if any.
std::vector<pixie::Entity> WiresOf(pixie::World& world, pixie::Entity piece);
// A bus net plus its pack input and unpack output bit leads. Does not cross logic components.
std::vector<pixie::Entity> BusHighlightWires(pixie::World& world, pixie::Entity wire);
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
// Removes a pack's bus wires out and its wires into inputs from `first` on, or an unpack's bus wire in
// and its wires out of outputs from `first` on: what no longer fits its width.
void RemoveBusWires(pixie::World& world, pixie::Entity piece, int first);

// Describes Wire for tools and scenes.
void DescribeWire(pixie::ComponentTypes& types);
