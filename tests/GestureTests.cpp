#include "Check.hpp"
#include "Rig.hpp"

#include <cmath>
#include <numbers>

TEST(GroupDragMovesInternalAndTerminalBendsButKeepsFarExternalBends) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-256.0, 0.0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {0.0, 0.0});
    const auto outside = CreatePiece(rig.world, PieceKind::Lamp, {256.0, 0.0});
    const std::vector<pxPoint> bends{{-160.0, -64.0}, {-96.0, -64.0}};
    const std::vector<pxPoint> externalBends{{-128.0, 96.0}, {128.0, 96.0}};
    const auto internal = CreateWire(rig.world, source, lamp, 0, bends);
    const auto external = CreateWire(rig.world, source, outside, 0, externalBends);
    rig.Run(1);
    // Box selection includes the internal wire; drag through multiple intermediate cursor positions.
    rig.DragTo(rig.Screen({-300.0, -100.0}), rig.Screen({40.0, 40.0}));
    CHECK(rig.Game().Selection(rig.world).size() == 2);
    rig.DragTo(rig.Screen({-256.0, 0.0}), rig.Screen({-192.0, 64.0}));
    CHECK(source.Get<pixie::Transform2D>().position == pxPoint(-192.0, 64.0));
    CHECK(lamp.Get<pixie::Transform2D>().position == pxPoint(64.0, 64.0));
    for (std::size_t i = 0; i < bends.size(); ++i) {
        CHECK(internal.Get<Wire>().bends[i] == bends[i] + pxVec2(64.0, 64.0));
    }
    CHECK(external.Get<Wire>().bends.front() == externalBends.front() + pxVec2(64.0, 64.0));
    CHECK(external.Get<Wire>().bends.back() == externalBends.back());
    CHECK(internal.Get<pixie::Path>().points.front() == GeometryOf(source)->Output()->end);
    CHECK(internal.Get<pixie::Path>().points.back() == GeometryOf(lamp)->inputs[0].end);
    // A second drag captures a fresh baseline, without accumulating the previous gesture again.
    rig.DragTo(rig.Screen({-192.0, 64.0}), rig.Screen({-224.0, 96.0}));
    CHECK(internal.Get<Wire>().bends[0] == bends[0] + pxVec2(32.0, 96.0));
    rig.Run(60);
    CHECK(rig.Lit(lamp) && rig.Lit(outside));
}

// The whole of stage 1 with the player's gestures: pieces placed from the hotbar's keys and its
// slots, wired through a bend, a source switched off and on, and the lamp lit.
TEST(GesturesLightTheLamp) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    CHECK(lamp.IsAlive() && rig.WireCount() == 3);
    CHECK(!rig.Game().IsWiring() && !rig.Game().Tool());

    // Both sources start on: the AND gives 1 and the lamp lights a few steps later.
    rig.Run(120);
    CHECK(rig.Lit(lamp));
    CHECK(rig.Game().Message().find("lamp is lit") != std::string::npos);

    // A click on a source switches it: off, the lamp goes dark; on again, it lights again.
    pixie::Entity source;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == PieceKind::Power && !source) {
            source = e;
        }
    });
    rig.Click(rig.Screen(source.Get<pixie::Transform2D>().position));
    CHECK(!source.Get<Piece>().on);
    rig.Run(120);
    CHECK(!rig.Lit(lamp));
    rig.Click(rig.Screen(source.Get<pixie::Transform2D>().position));
    rig.Run(120);
    CHECK(source.Get<Piece>().on && rig.Lit(lamp));
}

TEST(TheHotbarChoosesByKeyAndBySlot) {
    Rig rig;
    rig.Press(pixie::Key::Num3);
    CHECK(rig.Game().Tool() == PieceKind::And);
    rig.Press(pixie::Key::Num3);
    CHECK(!rig.Game().Tool());
    const pxRect relay = Sandbox::SlotRect(10);
    rig.Click(pxPoint(relay.x + 10.0, relay.y + 10.0));
    CHECK(rig.Game().Tool() == PieceKind::Relay);
    // The right button puts the piece down.
    rig.Click(pxPoint(600.0, 300.0), pixie::MouseButton::Right);
    CHECK(!rig.Game().Tool());
    // A click on the hotbar's panel, between slots, places nothing.
    rig.Press(pixie::Key::Num1);
    rig.Click(pxPoint(Sandbox::SlotRect(0).x + 4.0, Sandbox::SlotRect(1).y - 3.0));
    int pieces = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++pieces; });
    CHECK(pieces == 0);
}

TEST(WiringIsRefusedWhereTheRulesSay) {
    Rig rig;
    const pixie::Entity a = rig.Place(PieceKind::Power, pxPoint(-256.0, -64.0));
    const pixie::Entity b = rig.Place(PieceKind::Power, pxPoint(-256.0, 64.0));
    const pixie::Entity gate = rig.Place(PieceKind::And, pxPoint(0.0, 0.0));

    // Starting at an input says why, and starts nothing.
    rig.Click(rig.InputEnd(gate, 0));
    CHECK(!rig.Game().IsWiring() && rig.Game().Message().find("starts at an output") != std::string::npos);

    // Near a valid input, the wire snaps to it: a click 14 view pixels off still ends there.
    rig.Click(rig.OutputEnd(a));
    CHECK(rig.Game().IsWiring());
    const pxPoint pin = rig.InputEnd(gate, 0);
    rig.Click(pxPoint(pin.x - 14.0, pin.y));
    CHECK(!rig.Game().IsWiring() && rig.WireCount() == 1);

    // A second wire into the same input is refused, and the wire being drawn stays.
    rig.Click(rig.OutputEnd(b));
    rig.Click(rig.InputEnd(gate, 0));
    CHECK(rig.Game().IsWiring() && rig.WireCount() == 1 && rig.Game().Message().find("already wired") != std::string::npos);
    // Esc cancels it.
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().IsWiring());

    // Into its own input: refused.
    rig.Click(rig.OutputEnd(gate));
    rig.Click(rig.InputEnd(gate, 1));
    CHECK(rig.WireCount() == 1 && rig.Game().Message().find("own input") != std::string::npos);
    rig.Click(pxPoint(700.0, 400.0), pixie::MouseButton::Right);
    CHECK(!rig.Game().IsWiring());
}

TEST(SelectedPiecesMoveTurnMirrorAndGoAway) {
    Rig rig;
    const pixie::Entity a = rig.Place(PieceKind::Power, pxPoint(-256.0, 0.0));
    const pixie::Entity gate = rig.Place(PieceKind::Not, pxPoint(0.0, 0.0));
    rig.Wire(a, gate, 0);
    const pixie::Entity wire = WireInto(rig.world, gate, 0);

    // A drag on the body moves the piece on the grid, and its wire follows.
    rig.DragTo(rig.Screen(pxPoint(0.0, 0.0)), rig.Screen(pxPoint(70.0, 90.0)));
    const pxPoint moved = gate.Get<pixie::Transform2D>().position;
    CHECK(moved == pxPoint(64.0, 96.0));
    CHECK(wire.Get<pixie::Path>().points.back() == GeometryOf(gate)->inputs[0].end);

    // R turns a quarter, F mirrors; the wire follows each.
    rig.Click(rig.Screen(moved));
    rig.Press(pixie::Key::R);
    CHECK(std::abs(gate.Get<pixie::Transform2D>().rotation - std::numbers::pi / 2.0) < 1e-9);
    rig.Press(pixie::Key::F);
    CHECK(gate.Get<pixie::Transform2D>().scale.x < 0.0);
    CHECK(wire.Get<pixie::Path>().points.back() == GeometryOf(gate)->inputs[0].end);

    // + gives an AND more inputs; - takes them, with their wires.
    const pixie::Entity both = rig.Place(PieceKind::And, pxPoint(0.0, -192.0));
    rig.Press(pixie::Key::Equal);
    CHECK(both.Get<Piece>().inputs == 3);
    rig.Press(pixie::Key::Minus);
    rig.Press(pixie::Key::Minus);
    rig.Press(pixie::Key::Minus);
    CHECK(both.Get<Piece>().inputs == 1);

    // Delete removes the selected piece and its wires.
    rig.Click(rig.Screen(moved));
    rig.Press(pixie::Key::Delete);
    CHECK(!gate.IsAlive() && !wire.IsAlive() && a.IsAlive());
}
