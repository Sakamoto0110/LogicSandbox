#include "Check.hpp"
#include "Rig.hpp"
#include "Chips.hpp"
#include "EditHistory.hpp"
#include "pixie/runtime/PlayerExit.hpp"
#include <array>
#include <algorithm>

namespace {
pxPoint Middle(pxRect r) { return {r.x + r.width * 0.5, r.y + r.height * 0.5}; }
pixie::Entity OfKind(Rig& rig, PieceKind kind) {
    pixie::Entity found;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) { if (p.kind == kind) found = e; });
    return found;
}
}

TEST(PolishPlayerStartsPausedAtNormalSpeed) {
    LogicSandboxProject project;
    pixie::World world;
    pixie::Camera2D camera;
    project.SetInitializeLibrary(false); project.SetReopenLast(false);
    project.Build(world, camera);
    CHECK(project.GetSandbox().GetPanel().Paused());
    CHECK(project.GetSandbox().GetPanel().SignalSpeed() == kSignalSpeed);
}

TEST(PolishUndoRedoCreationMovementAndBranchingThroughKeys) {
    Rig rig;
    const auto piece = rig.Place(PieceKind::And, {0, 0});
    CHECK(piece.IsAlive());
    rig.PressWithControl(pixie::Key::Z);
    CHECK(!OfKind(rig, PieceKind::And));
    rig.PressWithControl(pixie::Key::U);
    auto restored = OfKind(rig, PieceKind::And);
    CHECK(restored);
    rig.Press(pixie::Key::Escape);
    rig.DragTo(rig.Screen({0, 0}), rig.Screen({64, 32}));
    CHECK(restored.Get<pixie::Transform2D>().position == pxPoint(64, 32));
    rig.PressWithControl(pixie::Key::Z);
    CHECK(restored.Get<pixie::Transform2D>().position == pxPoint(0, 0));
    rig.PressWithControl(pixie::Key::U);
    CHECK(restored.Get<pixie::Transform2D>().position == pxPoint(64, 32));
    rig.PressWithControl(pixie::Key::Z);
    rig.DragTo(rig.Screen({0, 0}), rig.Screen({-64, 32}));
    rig.PressWithControl(pixie::Key::U);
    CHECK(restored.Get<pixie::Transform2D>().position == pxPoint(-64, 32));
}

TEST(PolishHistoryRestoresDeletedChipContainmentAndWireEndpoints) {
    Rig rig;
    const auto from = CreatePiece(rig.world, PieceKind::In, {-100, 0});
    const auto to = CreatePiece(rig.world, PieceKind::Out, {100, 0});
    const auto wire = CreateWire(rig.world, from, to, 0, {});
    const auto chip = MakeChip(rig.world, std::array{from, to, wire}, "history chip", {0, 0});
    const auto power = CreatePiece(rig.world, PieceKind::Power, {-300, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {300, 0});
    const auto incoming = CreateWire(rig.world, power, chip, 0, {});
    const auto outgoing = CreateWire(rig.world, chip, lamp, 0, {});
    EditHistory history;
    history.Begin(rig.world);
    DestroyChip(rig.world, chip);
    history.Commit(rig.world);
    CHECK(history.Undo(rig.world));
    const auto restored = OfKind(rig, PieceKind::Chip);
    const auto restoredIn = OfKind(rig, PieceKind::In);
    const auto restoredOut = OfKind(rig, PieceKind::Out);
    CHECK(restored && restoredIn && restoredOut);
    CHECK(restoredIn.Get<Inside>().chip == restored.Id());
    CHECK(restoredOut.Get<Inside>().chip == restored.Id());
    const auto restoredWire = WireInto(rig.world, restoredOut, 0);
    CHECK(restoredWire && restoredWire.Get<Wire>().from == restoredIn.Id());
    CHECK(incoming.Get<Wire>().to == restored.Id());
    CHECK(outgoing.Get<Wire>().from == restored.Id());
    rig.Run(60);
    CHECK(rig.Lit(lamp));
    CHECK(history.Redo(rig.world));
    CHECK(!OfKind(rig, PieceKind::Chip));
    CHECK(history.Undo(rig.world));
    CHECK(OfKind(rig, PieceKind::In).Get<Inside>().chip == OfKind(rig, PieceKind::Chip).Id());
}

TEST(PolishTerminalWireBendFollowsOnlyItsMovedEndpoint) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-240, 0});
    const auto target = CreatePiece(rig.world, PieceKind::Lamp, {160, 0});
    const auto wire = CreateWire(rig.world, source, target, 0, {{-120, 96}, {80, 96}});
    rig.DragTo(rig.Screen({160, 0}), rig.Screen({224, 32}));
    CHECK(source.Get<pixie::Transform2D>().position == pxPoint(-240, 0));
    CHECK(wire.Get<Wire>().bends.front() == pxPoint(-120, 96));
    CHECK(wire.Get<Wire>().bends.back() == pxPoint(144, 128));
    rig.PressWithControl(pixie::Key::Z);
    CHECK(wire.Get<Wire>().bends.back() == pxPoint(80, 96));
}

TEST(PolishDeviceSideHandlesResizeAxesIndependently) {
    Rig rig;
    const auto display = CreatePiece(rig.world, PieceKind::Display8, {0, 0});
    const auto chip = MakeChip(rig.world, std::array{display}, "stretch display", {0, 0}, true);
    chip.Get<Piece>().width = 320; chip.Get<Piece>().height = 160;
    chip.Get<pixie::Transform2D>().scale = {1, 1};
    rig.Game().SelectOnly(std::array{chip});
    const auto before = chip.Get<pixie::Transform2D>();
    const auto right = BoxPoint(before, {160, 0});
    rig.DragTo(rig.Screen(right), rig.Screen({right.x + 64, right.y}));
    CHECK(chip.Get<pixie::Transform2D>().scale.x > before.scale.x);
    CHECK(chip.Get<pixie::Transform2D>().scale.y == before.scale.y);
    rig.PressWithControl(pixie::Key::Z);
    CHECK(chip.Get<pixie::Transform2D>().scale == before.scale);
}

TEST(PolishUnlockInsideAndRevealAllDoNotChangeElectricalConnections) {
    Rig rig;
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto inner = MakeChip(rig.world, std::array{gate}, "inner", {0, 0});
    const auto outer = MakeChip(rig.world, std::array{inner}, "outer", {0, 0});
    rig.Game().Enter(rig.world, rig.camera, outer);
    rig.Frame();
    CHECK(!EditingChip(rig.world));
    rig.Press(pixie::Key::E);
    CHECK(EditingChip(rig.world) == outer);
    rig.Click(Middle(Sandbox::ButtonRect(Action::RevealAll)));
    CHECK(inner.Get<Chip>().revealed && outer.Get<Chip>().revealed);
    CHECK(inner.Get<Inside>().chip == outer.Id());
    CHECK(gate.Get<Inside>().chip == inner.Id());
    CHECK(inner.Get<Chip>().locked);
    rig.Click(Middle(Sandbox::ButtonRect(Action::RevealAll)));
    CHECK(!inner.Get<Chip>().revealed && !outer.Get<Chip>().revealed);
}

TEST(PolishBusHoverIncludesFanoutAndBitEndpointsButNotOtherLogic) {
    Rig rig;
    const auto pack = CreatePiece(rig.world, PieceKind::Pack, {-120, 0});
    const auto unpack = CreatePiece(rig.world, PieceKind::Unpack, {120, 0});
    const auto second = CreatePiece(rig.world, PieceKind::Unpack, {120, 240});
    const auto power = CreatePiece(rig.world, PieceKind::Power, {-240, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {240, 0});
    const auto unrelated = CreatePiece(rig.world, PieceKind::Lamp, {300, 240});
    const auto bus = CreateWire(rig.world, pack, unpack, 0, {});
    const auto branch = CreateWire(rig.world, pack, second, 0, {});
    const auto input = CreateWire(rig.world, power, pack, 0, {});
    const auto output = CreateWire(rig.world, unpack, lamp, 0, {});
    const auto other = CreateWire(rig.world, power, unrelated, 0, {});
    const auto highlighted = BusHighlightWires(rig.world, bus);
    for (const auto expected : std::array{bus, branch, input, output})
        CHECK(std::find(highlighted.begin(), highlighted.end(), expected) != highlighted.end());
    CHECK(std::find(highlighted.begin(), highlighted.end(), other) == highlighted.end());
}

TEST(PolishMenusConsumeClicksAndRestoreThePreviousPauseState) {
    Rig rig;
    rig.project.SetMenusEnabled(true);
    rig.Game().GetPanel().TogglePause();
    CHECK(rig.project.MenuVisible());
    rig.Click(Middle(LogicSandboxProject::MenuButtonRect({1280, 720}, 0)));
    CHECK(!rig.project.MenuVisible());
    CHECK(rig.Game().GetPanel().Paused());
    CHECK(rig.world.Registry().storage<Piece>().empty());
    rig.Press(pixie::Key::Escape);
    CHECK(rig.project.MenuVisible());
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.project.MenuVisible() && rig.Game().GetPanel().Paused());
    rig.Game().GetPanel().TogglePause();
    rig.Press(pixie::Key::Escape);
    CHECK(rig.project.MenuVisible() && rig.Game().GetPanel().Paused());
    rig.Click(Middle(LogicSandboxProject::MenuButtonRect({1280, 720}, 0)));
    CHECK(!rig.project.MenuVisible() && !rig.Game().GetPanel().Paused());
    rig.Press(pixie::Key::Escape);
    rig.Click(Middle(LogicSandboxProject::MenuButtonRect({1280, 720}, 1)));
    CHECK(rig.project.QuitRequested());
    CHECK(pixie::PlayerExitRequested(rig.world));
    pixie::World independent;
    CHECK(!pixie::PlayerExitRequested(independent));
}

TEST(PolishEscapeKeepsItsExistingToolAndChipContext) {
    Rig rig;
    rig.project.SetMenusEnabled(true);
    rig.Press(pixie::Key::Enter);
    rig.Press(pixie::Key::Num1);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.project.MenuVisible());
    rig.Press(pixie::Key::Escape);
    CHECK(rig.project.MenuVisible());
    rig.Press(pixie::Key::Escape);
    const auto gate = CreatePiece(rig.world, PieceKind::And, {0, 0});
    const auto chip = MakeChip(rig.world, std::array{gate}, "context", {0, 0});
    rig.Game().Enter(rig.world, rig.camera, chip);
    rig.Frame();
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().Viewing() && !rig.project.MenuVisible());
}

TEST(PolishZoomLimitFocusesInsideInsteadOfStrandingNestedContents) {
    Rig rig;
    const auto gate = CreatePiece(rig.world, PieceKind::And, {0, 0});
    const auto chip = MakeChip(rig.world, std::array{gate}, "zoom focus", {0, 0});
    rig.camera.SetZoom(pixie::Camera2D::kMaxZoom);
    rig.input.SetCursor(rig.Screen(chip.Get<pixie::Transform2D>().position));
    rig.input.AddScroll({0, 1});
    rig.Frame();
    CHECK(ViewedChip(rig.world) == chip.Id());
    CHECK(rig.camera.Zoom() < pixie::Camera2D::kMaxZoom);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().Viewing());
}

TEST(PolishUndoInsideKeepsTheCurrentEditingContext) {
    Rig rig;
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto chip = MakeChip(rig.world, std::array{gate}, "edit history", {0, 0});
    rig.Game().Enter(rig.world, rig.camera, chip);
    rig.Frame(); rig.Press(pixie::Key::E); rig.Frame();
    const auto before = gate.Get<Inside>().position;
    const auto at = gate.Get<pixie::Transform2D>().position;
    rig.DragTo(rig.Screen(at), rig.Screen(at + pxVec2(64, 32)));
    CHECK(gate.Get<Inside>().position != before);
    rig.PressWithControl(pixie::Key::Z);
    CHECK(gate.Get<Inside>().position == before);
    CHECK(ViewedChip(rig.world) == chip.Id() && EditingChip(rig.world) == chip);
}
