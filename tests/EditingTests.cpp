#include "Check.hpp"
#include "Rig.hpp"

#include "pixie/runtime/Path.hpp"

#include <cmath>

namespace {

// The middle of a wire's longest run, on the screen: a point on the wire away from its pins.
pxPoint OnWire(Rig& rig, pixie::Entity wire) {
    const std::vector<pxPoint>& points = wire.Get<pixie::Path>().points;
    std::size_t longest = 0;
    double length = -1.0;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const double l = std::hypot(points[i + 1].x - points[i].x, points[i + 1].y - points[i].y);
        if (l > length) {
            length = l;
            longest = i;
        }
    }
    return rig.Screen(pxPoint::Lerp(points[longest], points[longest + 1], 0.5));
}

void ShiftClick(Rig& rig, pxPoint screen) {
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.Click(screen);
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
}

pixie::Entity PieceOf(Rig& rig, PieceKind kind) {
    pixie::Entity found;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == kind && !found) {
            found = e;
        }
    });
    return found;
}

} // namespace

// A click selects a wire, Shift adds or removes one, and a click on a selected wire's bend selects
// it; Del then removes that bend alone, and the wire routes again without it.
TEST(ClicksSelectWiresAndTheirBends) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    const pixie::Entity gate = PieceOf(rig, PieceKind::And);
    const pixie::Entity bent = WireInto(rig.world, lamp, 0);
    const pixie::Entity straight = WireInto(rig.world, gate, 0);
    CHECK(bent && straight && bent.Get<Wire>().bends.size() == 1);

    rig.Click(OnWire(rig, bent));
    auto wires = rig.Game().SelectedWires(rig.world);
    CHECK(wires.size() == 1 && wires.front().Id() == bent.Id());
    CHECK(rig.Game().Selection(rig.world).empty() && !rig.Game().SelectedBend());

    ShiftClick(rig, OnWire(rig, straight));
    CHECK(rig.Game().SelectedWires(rig.world).size() == 2);
    ShiftClick(rig, OnWire(rig, straight));
    CHECK(rig.Game().SelectedWires(rig.world).size() == 1);

    // The bend at (96, 0), on the selected wire.
    rig.Click(rig.Screen(pxPoint(96.0, 0.0)));
    const std::optional<BendRef> bend = rig.Game().SelectedBend();
    CHECK(bend && bend->wire.Id() == bent.Id() && bend->index == 0);

    rig.Press(pixie::Key::Delete);
    CHECK(bent.IsAlive() && bent.Get<Wire>().bends.empty() && rig.WireCount() == 3);
    CHECK(!rig.Game().SelectedBend() && rig.Game().SelectedWires(rig.world).size() == 1);
    const std::vector<pxPoint>& route = bent.Get<pixie::Path>().points;
    const pxPoint end = GeometryOf(lamp)->inputs[0].end;
    CHECK(std::abs(route.back().x - end.x) < 1e-6 && std::abs(route.back().y - end.y) < 1e-6);
    rig.Run(120);
    CHECK(rig.Lit(lamp));

    // A click on empty space forgets the selection.
    rig.Click(rig.Screen(pxPoint(400.0, 300.0)));
    CHECK(rig.Game().SelectedWires(rig.world).empty());
}

// Del removes the selected wires, and the pieces they fed evaluate again; with pieces selected too,
// it removes both.
TEST(DelRemovesSelectedWiresAndPieces) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    rig.Run(120);
    CHECK(rig.Lit(lamp));

    rig.Click(OnWire(rig, WireInto(rig.world, lamp, 0)));
    rig.Press(pixie::Key::Delete);
    CHECK(rig.WireCount() == 2 && !WireInto(rig.world, lamp, 0));
    rig.Run(120);
    CHECK(!rig.Lit(lamp));

    // The lamp and the wire into the gate's first input, together.
    const pixie::Entity gate = PieceOf(rig, PieceKind::And);
    rig.Click(rig.Screen(lamp.Get<pixie::Transform2D>().position));
    ShiftClick(rig, OnWire(rig, WireInto(rig.world, gate, 0)));
    CHECK(rig.Game().Selection(rig.world).size() == 1 && rig.Game().SelectedWires(rig.world).size() == 1);
    rig.Press(pixie::Key::Delete);
    CHECK(!lamp.IsAlive() && rig.WireCount() == 1 && WireInto(rig.world, gate, 1));
}

// A right click on an input with a wire removes the wire, once no wire is being drawn and no piece
// is chosen; on a free input or an output it does nothing.
TEST(ARightClickOnAWiredInputUnwiresIt) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    rig.Run(120);
    CHECK(rig.Lit(lamp));

    // With a piece chosen, the first right click only puts it down.
    rig.Press(pixie::Key::Num3);
    rig.Click(rig.InputEnd(lamp, 0), pixie::MouseButton::Right);
    CHECK(!rig.Game().Tool() && rig.WireCount() == 3);

    rig.Click(rig.InputEnd(lamp, 0), pixie::MouseButton::Right);
    CHECK(rig.WireCount() == 2 && !WireInto(rig.world, lamp, 0));
    CHECK(rig.Game().Message() == "Wire removed.");
    rig.Run(120);
    CHECK(!rig.Lit(lamp));

    // Now free, and an output: nothing happens.
    rig.Click(rig.InputEnd(lamp, 0), pixie::MouseButton::Right);
    rig.Click(rig.OutputEnd(PieceOf(rig, PieceKind::And)), pixie::MouseButton::Right);
    CHECK(rig.WireCount() == 2);
}
