#include "CircuitWorld.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Wires.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/World.hpp"

#include <cmath>

pxPoint SnapToCircuitGrid(pxPoint point) {
    return {std::round(point.x / kCircuitGrid) * kCircuitGrid,
            std::round(point.y / kCircuitGrid) * kCircuitGrid};
}

void DescribeCircuitComponents(pixie::ComponentTypes& types) {
    DescribePiece(types);
    DescribeWire(types);
    DescribeChips(types);
}

void PrepareCircuitWorld(pixie::World& world) {
    ViewChip(world, entt::null);
    world.Each<Piece>([](pixie::Entity piece, Piece&) { UpdateLook(piece, false); });
    RouteAllWires(world, true);
    PlaceContents(world, nullptr);
    // Keep wires dark until the first simulation step settles the circuit at rest.
    world.Each<const Wire, pixie::Path>([](pixie::Entity, const Wire&, pixie::Path& path) {
        path.color = kLow;
        path.fillColor = kLow;
        path.fill = 0.0;
    });
}
