#include "Check.hpp"
#include "Rig.hpp"

#include "pixie/runtime/Path.hpp"

#include <cmath>

namespace {

bool Near(pxPoint a, pxPoint b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
}

// Every run of a route is horizontal or vertical.
bool Orthogonal(const std::vector<pxPoint>& route) {
    for (std::size_t i = 0; i + 1 < route.size(); ++i) {
        if (std::abs(route[i].x - route[i + 1].x) > 1e-6 && std::abs(route[i].y - route[i + 1].y) > 1e-6) {
            return false;
        }
    }
    return true;
}

// Whether the route goes through `point`, at a corner or straight through it.
bool PassesThrough(const std::vector<pxPoint>& route, pxPoint point) {
    const std::vector<pxPoint> dot = {point, point};
    return PolylinesTouch(route, dot);
}

} // namespace

TEST(RoutesRunAlongTheAxesThroughTheBends) {
    const Pin from{pxPoint(0.0, 0.0), pxPoint(10.0, 0.0), pxVec2(1.0, 0.0)};
    const Pin to{pxPoint(200.0, 100.0), pxPoint(190.0, 100.0), pxVec2(-1.0, 0.0)};
    const std::vector<pxPoint> straight = RouteWire(from, {}, to);
    CHECK(Near(straight.front(), from.end) && Near(straight.back(), to.end) && Orthogonal(straight));
    // Out of the output to the right, into the input from the left.
    CHECK(straight[1].x > from.end.x && std::abs(straight[1].y) < 1e-6);
    CHECK(straight[straight.size() - 2].x < to.end.x && std::abs(straight[straight.size() - 2].y - 100.0) < 1e-6);

    const std::vector<pxPoint> bends = {pxPoint(64.0, -80.0), pxPoint(144.0, 32.0)};
    const std::vector<pxPoint> bent = RouteWire(from, bends, to);
    CHECK(Orthogonal(bent) && PassesThrough(bent, bends[0]) && PassesThrough(bent, bends[1]));

    // Into a lamp from below: the last run goes up.
    const Pin lamp{pxPoint(300.0, -50.0), pxPoint(300.0, -40.0), pxVec2(0.0, 1.0)};
    const std::vector<pxPoint> up = RouteWire(from, {}, lamp);
    CHECK(Orthogonal(up) && Near(up.back(), lamp.end) && up[up.size() - 2].y > lamp.end.y);

    // Following the cursor, the route ends at it.
    const std::vector<pxPoint> loose = RouteToPoint(from, bends, pxPoint(250.0, 250.0));
    CHECK(Orthogonal(loose) && Near(loose.back(), pxPoint(250.0, 250.0)));
}

TEST(PolylinesTouchWhenTheyCrossMeetOrOverlap) {
    const std::vector<pxPoint> h = {pxPoint(0.0, 0.0), pxPoint(100.0, 0.0)};
    CHECK(PolylinesTouch(h, std::vector<pxPoint>{pxPoint(50.0, -50.0), pxPoint(50.0, 50.0)}));
    CHECK(PolylinesTouch(h, std::vector<pxPoint>{pxPoint(50.0, -50.0), pxPoint(50.0, 0.0)}));
    CHECK(PolylinesTouch(h, std::vector<pxPoint>{pxPoint(80.0, 0.0), pxPoint(150.0, 0.0)}));
    CHECK(!PolylinesTouch(h, std::vector<pxPoint>{pxPoint(0.0, 10.0), pxPoint(100.0, 10.0)}));
    CHECK(!PolylinesTouch(h, std::vector<pxPoint>{pxPoint(101.0, -5.0), pxPoint(101.0, 5.0)}));
}

TEST(TheWiringRules) {
    Rig rig;
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, -64.0));
    const pixie::Entity b = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, 64.0));
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::And, pxPoint(0.0, 0.0));
    const pixie::Entity other = CreatePiece(rig.world, PieceKind::Or, pxPoint(0.0, 160.0));
    const auto route = [&](pixie::Entity from, pixie::Entity to, int pin) {
        return RouteWire(*GeometryOf(from)->Output(), {}, GeometryOf(to)->inputs[static_cast<std::size_t>(pin)]);
    };

    // A gate never feeds itself; an input that does not exist is refused.
    CHECK(CheckWire(rig.world, gate, gate, 0, route(gate, gate, 0)) == WireProblem::ToItself);
    CHECK(CheckWire(rig.world, a, gate, 2, {}) == WireProblem::NoSuchInput);

    CHECK(CheckWire(rig.world, a, gate, 0, route(a, gate, 0)) == WireProblem::None);
    CreateWire(rig.world, a, gate, 0, {});
    // One wire per input; an output feeds any number, and wires from it may meet.
    CHECK(CheckWire(rig.world, b, gate, 0, route(b, gate, 0)) == WireProblem::InputTaken);
    CHECK(CheckWire(rig.world, a, gate, 1, route(a, gate, 1)) == WireProblem::None);
    CHECK(CheckWire(rig.world, a, other, 0, route(a, other, 0)) == WireProblem::None);

    // From b, straight up through a's wire to the OR above it: it crosses, and is made all the same.
    const std::vector<pxPoint> across =
        RouteWire(*GeometryOf(b)->Output(), std::vector<pxPoint>{pxPoint(-160.0, -160.0)}, GeometryOf(other)->inputs[1]);
    CHECK(PolylinesTouch(across, rig.world.Wrap(WireInto(rig.world, gate, 0).Id()).Get<pixie::Path>().points));
    CHECK(CheckWire(rig.world, b, other, 1, across) == WireProblem::None);
}

TEST(MovingAPieceRoutesItsWiresAgain) {
    Rig rig;
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, 0.0));
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::Buf, pxPoint(0.0, 0.0));
    const pixie::Entity wire = CreateWire(rig.world, a, gate, 0, {pxPoint(-128.0, -96.0)});
    gate.Get<pixie::Transform2D>().position = pxPoint(64.0, 128.0);
    RouteWiresOf(rig.world, gate);
    const auto& points = wire.Get<pixie::Path>().points;
    CHECK(Near(points.back(), GeometryOf(gate)->inputs[0].end) && Near(points.front(), GeometryOf(a)->Output()->end));
    // The bend is kept.
    CHECK(PassesThrough(points, pxPoint(-128.0, -96.0)) && Orthogonal(points));
}

TEST(FewerInputsDropTheirWires) {
    Rig rig;
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, -64.0));
    const pixie::Entity b = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, 64.0));
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::Or, pxPoint(0.0, 0.0));
    CreateWire(rig.world, a, gate, 0, {});
    CreateWire(rig.world, b, gate, 1, {});
    CHECK(rig.WireCount() == 2);
    gate.Get<Piece>().inputs = 1;
    RemoveWiresFrom(rig.world, gate, 1);
    CHECK(rig.WireCount() == 1 && WireInto(rig.world, gate, 0).IsAlive() && !WireInto(rig.world, gate, 1).IsAlive());
    RemovePiece(rig.world, gate);
    CHECK(rig.WireCount() == 0 && a.IsAlive());
}
