#include "Check.hpp"
#include "Rig.hpp"
#include "Chips.hpp"
#include "pixie/runtime/Scene.hpp"

#include "pixie/runtime/Path.hpp"

#include <cmath>
#include <format>

namespace {

bool Near(pxPoint a, pxPoint b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
}

// A wire from a new source to a new BUF, laid along `points` (its route set by hand).
pixie::Entity Laid(Rig& rig, std::vector<pxPoint> points, pixie::Entity from = {}) {
    if (!from) {
        from = CreatePiece(rig.world, PieceKind::Power, pxPoint(-2000.0, -2000.0));
    }
    const pixie::Entity to = CreatePiece(rig.world, PieceKind::Buf, pxPoint(2000.0, 2000.0));
    const pixie::Entity wire = CreateWire(rig.world, from, to, 0, {});
    wire.Get<pixie::Path>().points = std::move(points);
    return wire;
}

bool Holds(const Junction& junction, pixie::Entity wire) {
    return std::any_of(junction.wires.begin(), junction.wires.end(), [&](pixie::Entity e) { return e.Id() == wire.Id(); });
}

} // namespace

// A wire may now cross another: drawn with the player's clicks through the other's route, it is made,
// and one junction marks where they cross.
TEST(ACrossingWireIsMadeAndMarked) {
    Rig rig;
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, 0.0));
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::Buf, pxPoint(0.0, 0.0));
    rig.Wire(a, gate, 0);
    const pixie::Entity b = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, -160.0));
    const pixie::Entity other = CreatePiece(rig.world, PieceKind::Buf, pxPoint(0.0, 160.0));
    // Through a bend below a's wire: down across it.
    const std::vector<pxPoint> across =
        RouteWire(*GeometryOf(b)->Output(), std::vector<pxPoint>{pxPoint(-128.0, 160.0)}, GeometryOf(other)->inputs[0]);
    CHECK(PolylinesTouch(across, WireInto(rig.world, gate, 0).Get<pixie::Path>().points));
    rig.Wire(b, other, 0, {pxPoint(-128.0, 160.0)});
    CHECK(rig.WireCount() == 2 && WireInto(rig.world, other, 0));
    const std::vector<Junction>& junctions = rig.Game().Junctions(rig.world);
    CHECK(junctions.size() == 1);
    CHECK(junctions.front().wires.size() == 2 && Holds(junctions.front(), WireInto(rig.world, gate, 0)) &&
          Holds(junctions.front(), WireInto(rig.world, other, 0)));
}

// One junction where two wires cross.
TEST(ACrossingIsOneJunction) {
    Rig rig;
    const pixie::Entity h = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)});
    const pixie::Entity v = Laid(rig, {pxPoint(0.0, -100.0), pxPoint(0.0, 100.0)});
    const std::vector<Junction> junctions = FindJunctions(std::vector<pixie::Entity>{h, v});
    CHECK(junctions.size() == 1 && Near(junctions.front().at, pxPoint(0.0, 0.0)));
    CHECK(junctions.front().wires.size() == 2 && junctions.front().wires[0].Id() == h.Id() && junctions.front().wires[1].Id() == v.Id());
    // One wire touching another's run from the side, without crossing it, meets it there too.
    const pixie::Entity t = Laid(rig, {pxPoint(50.0, -100.0), pxPoint(50.0, 0.0)});
    CHECK(FindJunctions(std::vector<pixie::Entity>{h, t}).size() == 1);
}

// Wires that run along each other: a junction at each end of the stretch they share, and none at a
// corner they turn together.
TEST(AnOverlapIsMarkedAtBothEnds) {
    Rig rig;
    const pixie::Entity a = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)});
    const pixie::Entity b = Laid(rig, {pxPoint(-50.0, -50.0), pxPoint(-50.0, 0.0), pxPoint(50.0, 0.0), pxPoint(50.0, 50.0)});
    std::vector<Junction> junctions = FindJunctions(std::vector<pixie::Entity>{a, b});
    CHECK(junctions.size() == 2);
    CHECK(std::any_of(junctions.begin(), junctions.end(), [](const Junction& j) { return Near(j.at, pxPoint(-50.0, 0.0)); }));
    CHECK(std::any_of(junctions.begin(), junctions.end(), [](const Junction& j) { return Near(j.at, pxPoint(50.0, 0.0)); }));

    // Sharing (-50, 0) to (0, 0) to (0, 50), around a corner: its two ends only.
    const pixie::Entity c = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(0.0, 0.0), pxPoint(0.0, 100.0)});
    const pixie::Entity d = Laid(rig, {pxPoint(-50.0, 0.0), pxPoint(0.0, 0.0), pxPoint(0.0, 50.0)});
    junctions = FindJunctions(std::vector<pixie::Entity>{c, d});
    CHECK(junctions.size() == 2);
    CHECK(std::none_of(junctions.begin(), junctions.end(), [](const Junction& j) { return Near(j.at, pxPoint(0.0, 0.0)); }));
}

// Wires from the same output carry its signal and meet at its pin: no junction, however they run.
TEST(WiresFromOneOutputMakeNoJunction) {
    Rig rig;
    const pixie::Entity source = CreatePiece(rig.world, PieceKind::Power, pxPoint(-300.0, 0.0));
    const pixie::Entity a = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)}, source);
    const pixie::Entity b = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(0.0, 0.0), pxPoint(0.0, 100.0)}, source);
    const pixie::Entity c = Laid(rig, {pxPoint(50.0, -100.0), pxPoint(50.0, 100.0)}, source);
    CHECK(FindJunctions(std::vector<pixie::Entity>{a, b, c}).empty());
}

// Three wires through one point: one junction with all three.
TEST(ThreeWiresThroughAPointAreOneJunction) {
    Rig rig;
    const pixie::Entity a = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)});
    const pixie::Entity b = Laid(rig, {pxPoint(0.0, -100.0), pxPoint(0.0, 100.0)});
    const pixie::Entity c = Laid(rig, {pxPoint(-100.0, -100.0), pxPoint(100.0, 100.0)});
    const std::vector<Junction> junctions = FindJunctions(std::vector<pixie::Entity>{a, b, c});
    CHECK(junctions.size() == 1 && junctions.front().wires.size() == 3);
}

// The junctions on view follow the wires: found again when one moves.
TEST(JunctionsFollowTheWires) {
    Rig rig;
    Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)});
    const pixie::Entity v = Laid(rig, {pxPoint(0.0, -100.0), pxPoint(0.0, 100.0)});
    CHECK(rig.Game().Junctions(rig.world).size() == 1 && Near(rig.Game().Junctions(rig.world).front().at, pxPoint(0.0, 0.0)));
    v.Get<pixie::Path>().points = {pxPoint(40.0, -100.0), pxPoint(40.0, 100.0)};
    CHECK(Near(rig.Game().Junctions(rig.world).front().at, pxPoint(40.0, 0.0)));
    v.Get<pixie::Path>().points = {pxPoint(400.0, -100.0), pxPoint(400.0, 100.0)};
    CHECK(rig.Game().Junctions(rig.world).empty());
}

// The cursor on a junction finds it and its wires, each with a color of its own and what it joins;
// a little away, nothing.
TEST(HoveringAJunctionFindsItsWires) {
    Rig rig;
    const pixie::Entity h = Laid(rig, {pxPoint(-100.0, 0.0), pxPoint(100.0, 0.0)});
    const pixie::Entity v = Laid(rig, {pxPoint(0.0, -100.0), pxPoint(0.0, 100.0)});
    const std::optional<Junction> hovered = rig.Game().JunctionAt(rig.world, rig.camera, rig.Screen(pxPoint(0.0, 0.0)) + pxVec2(3.0, -2.0));
    CHECK(hovered && hovered->wires.size() == 2 && Holds(*hovered, h) && Holds(*hovered, v));
    CHECK(!rig.Game().JunctionAt(rig.world, rig.camera, rig.Screen(pxPoint(0.0, 0.0)) + pxVec2(12.0, 0.0)));
    CHECK(Sandbox::JunctionColor(0) != Sandbox::JunctionColor(1));

    const Wire& wire = h.Get<Wire>();
    const std::string expected = std::format("power source #{} -> BUF #{}, input 1", static_cast<std::uint64_t>(entt::to_entity(wire.from)),
                                             static_cast<std::uint64_t>(entt::to_entity(wire.to)));
    CHECK(Sandbox::DescribeWire(rig.world, h) == expected);
    rig.world.Wrap(wire.to).Get<Piece>().label = "S0";
    CHECK(Sandbox::DescribeWire(rig.world, h).ends_with("-> S0 #" + std::to_string(static_cast<std::uint64_t>(entt::to_entity(wire.to))) + ", input 1"));
}

TEST(MouseDragsAuthoredWireNodesWithoutMovingEndpointsOrOtherNodes) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-320, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {320, 0});
    const auto wire = CreateWire(rig.world, source, lamp, 0, {{-128, 64}, {128, 64}});
    rig.Run(60);
    const auto sourceAt = source.Get<pixie::Transform2D>().position, lampAt = lamp.Get<pixie::Transform2D>().position;
    rig.DragTo(rig.Screen({-128, 64}), rig.Screen({-80, 112}));
    CHECK(wire.Get<Wire>().bends == std::vector<pxPoint>({{-80, 112}, {128, 64}}));
    CHECK(source.Get<pixie::Transform2D>().position == sourceAt && lamp.Get<pixie::Transform2D>().position == lampAt);
    CHECK(wire.Get<Wire>().from == source.Id() && wire.Get<Wire>().to == lamp.Id());
    rig.DragTo(rig.Screen({-80, 112}), rig.Screen({-96, 96}));
    CHECK(wire.Get<Wire>().bends[0] == pxPoint(-96, 96));
    rig.Run(60);
    CHECK(rig.Lit(lamp));
    CHECK(wire.Get<pixie::Path>().points.front() == GeometryOf(source)->Output()->end);
    CHECK(wire.Get<pixie::Path>().points.back() == GeometryOf(lamp)->inputs[0].end);
}

TEST(MouseDragsAJunctionAcrossBothRoutesAndPreservesSeparateSignalsAndSavedNodes) {
    Rig rig;
    const auto a = CreatePiece(rig.world, PieceKind::Power, {-320, 0});
    const auto b = CreatePiece(rig.world, PieceKind::In, {-256, -160});
    const auto x = CreatePiece(rig.world, PieceKind::Lamp, {320, 0});
    const auto y = CreatePiece(rig.world, PieceKind::Lamp, {128, 160});
    const auto h = CreateWire(rig.world, a, x, 0, {});
    const auto v = CreateWire(rig.world, b, y, 0, {{-128, -160}, {-128, 160}});
    rig.Run(60);
    CHECK(rig.Lit(x) && !rig.Lit(y));
    const auto junctions = rig.Game().Junctions(rig.world);
    CHECK(junctions.size() == 1);
    if (junctions.empty()) return;
    const auto at = junctions.front().at;
    const auto target = Sandbox::Snap(at + pxVec2(48, 48));
    CHECK(rig.Game().JunctionAt(rig.world, rig.camera, rig.Screen(at)).has_value());
    const auto hBefore = h.Get<Wire>().bends, vBefore = v.Get<Wire>().bends;
    rig.Click(rig.Screen(at));
    CHECK(h.Get<Wire>().bends == hBefore && v.Get<Wire>().bends == vBefore);
    rig.DragTo(rig.Screen(at), rig.Screen(target));
    CHECK(std::find(h.Get<Wire>().bends.begin(), h.Get<Wire>().bends.end(), target) != h.Get<Wire>().bends.end());
    CHECK(std::find(v.Get<Wire>().bends.begin(), v.Get<Wire>().bends.end(), target) != v.Get<Wire>().bends.end());
    const auto moved = rig.Game().JunctionAt(rig.world, rig.camera, rig.Screen(target));
    CHECK(moved && Holds(*moved, h) && Holds(*moved, v));
    CHECK(h.Get<Wire>().from == a.Id() && h.Get<Wire>().to == x.Id());
    CHECK(v.Get<Wire>().from == b.Id() && v.Get<Wire>().to == y.Id());
    rig.Run(60);
    CHECK(rig.Lit(x) && !rig.Lit(y));
    pixie::World loaded{2};
    const auto read = pixie::ReadEntities(loaded, rig.types, pixie::WriteEntities(rig.world, rig.types, std::vector{a, b, x, y, h, v}), pixie::SceneIds::New);
    CHECK(read.ok);
    int atTarget = 0;
    loaded.Each<const Wire>([&](pixie::Entity, const Wire& wire) {
        if (std::find(wire.bends.begin(), wire.bends.end(), target) != wire.bends.end()) ++atTarget;
    });
    CHECK(atTarget == 2);
}

TEST(MouseDragsAutomaticCornersOnlyAfterThresholdAndEscapeRestoresTheRoute) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-320, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {320, 160});
    const auto wire = CreateWire(rig.world, source, lamp, 0, {});
    rig.Run(1);
    const auto original = wire.Get<pixie::Path>().points;
    CHECK(original.size() > 2);
    if (original.size() <= 2) return;
    const auto corner = original[1];
    rig.Click(rig.Screen(corner));
    CHECK(wire.Get<Wire>().bends.empty());
    rig.DragTo(rig.Screen(corner), rig.Screen(corner) + pxVec2(2, 1));
    CHECK(wire.Get<Wire>().bends.empty());
    rig.input.SetCursor(rig.Screen(corner)); rig.input.SetMouseButton(0, true); rig.Frame();
    rig.MoveTo(rig.Screen(corner + pxVec2(-32, 48)));
    CHECK(!wire.Get<Wire>().bends.empty());
    rig.Press(pixie::Key::Escape);
    CHECK(wire.Get<Wire>().bends.empty() && wire.Get<pixie::Path>().points == original);
    rig.input.SetMouseButton(0, false); rig.Frame();
    rig.DragTo(rig.Screen(corner), rig.Screen(corner + pxVec2(-32, 48)));
    CHECK(wire.Get<Wire>().bends == std::vector<pxPoint>({Sandbox::Snap(corner + pxVec2(-32, 48))}));
}

TEST(MouseNodeDraggingEditsOnlyTheUnlockedChipLevel) {
    Rig rig;
    const auto input = CreatePiece(rig.world, PieceKind::In, {-320, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {320, 0});
    const auto wire = CreateWire(rig.world, input, output, 0, {{-128, 64}, {128, 64}});
    const auto chip = MakeChip(rig.world, std::vector{input, output, wire}, "nodes", {0, 0}, true, true);
    rig.Game().Enter(rig.world, rig.camera, chip); rig.Frame();
    const auto before = wire.Get<Wire>().bends;
    rig.DragTo(rig.Screen({-128, 64}), rig.Screen({-80, 112}));
    CHECK(wire.Get<Wire>().bends == before);
    chip.Get<Chip>().locked = false;
    chip.Get<Chip>().placed = false;
    rig.Frame();
    rig.DragTo(rig.Screen({-128, 64}), rig.Screen({-80, 112}));
    CHECK(wire.Get<Wire>().bends[0] == pxPoint(-80, 112));
    CHECK(wire.Get<Inside>().chip == chip.Id());
    CHECK(wire.Get<Wire>().bends[1] == before[1]);
}

TEST(MouseDraggingAPieceBodyTakesPriorityOverAWireNodeBehindIt) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-320, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {320, 0});
    const auto wire = CreateWire(rig.world, source, lamp, 0, {{0, 64}});
    const auto piece = CreatePiece(rig.world, PieceKind::Buf, {0, 64});
    rig.DragTo(rig.Screen({0, 64}), rig.Screen({48, 96}));
    CHECK(piece.Get<pixie::Transform2D>().position == pxPoint(48, 96));
    CHECK(wire.Get<Wire>().bends == std::vector<pxPoint>({{0, 64}}));
}
