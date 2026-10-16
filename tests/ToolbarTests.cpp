#include "Check.hpp"
#include "Rig.hpp"

#include "Saves.hpp"

#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>

namespace {

void ShiftDrag(Rig& rig, pxPoint from, pxPoint to) {
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.DragTo(from, to);
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
}

void ClickButton(Rig& rig, Action action) {
    const pxRect r = Sandbox::ButtonRect(action);
    rig.Click(pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5));
}

int Count(Rig& rig, PieceKind kind) {
    int count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece& p) { count += p.kind == kind ? 1 : 0; });
    return count;
}

int Pieces(Rig& rig) {
    int count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++count; });
    return count;
}

bool Near(pxPoint a, pxPoint b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
}

// The demo's two sources and its gate, in a box from empty space above and left of them.
void BoxTheLeftHalf(Rig& rig) {
    rig.DragTo(rig.Screen(pxPoint(-320.0, -128.0)), rig.Screen(pxPoint(0.0, 128.0)));
}

} // namespace

// A drag on empty space selects the pieces whose centers are in its box and the wires between them;
// with Shift, it adds to the selection; a click on empty space clears it.
TEST(ABoxSelectsPiecesAndTheWiresBetweenThem) {
    Rig rig;
    BuildDemo(rig);
    BoxTheLeftHalf(rig);
    CHECK(rig.Game().Selection(rig.world).size() == 3);
    CHECK(rig.Game().SelectedWires(rig.world).size() == 2);

    // Around the lamp, with Shift: the wire from the gate to the lamp joins too.
    ShiftDrag(rig, rig.Screen(pxPoint(130.0, -170.0)), rig.Screen(pxPoint(230.0, -60.0)));
    CHECK(rig.Game().Selection(rig.world).size() == 4 && rig.Game().SelectedWires(rig.world).size() == 3);

    // Without Shift, a box replaces the selection; a click clears it.
    rig.DragTo(rig.Screen(pxPoint(130.0, -170.0)), rig.Screen(pxPoint(230.0, -60.0)));
    CHECK(rig.Game().Selection(rig.world).size() == 1 && rig.Game().SelectedWires(rig.world).empty());
    rig.Click(rig.Screen(pxPoint(400.0, 300.0)));
    CHECK(rig.Game().Selection(rig.world).empty());
}

// Copy takes the selected pieces and the wires between them; the Paste button adds them under new
// scene IDs, 32 units aside and further at each paste, wired among themselves and selected; Ctrl + V
// pastes them around the cursor.
TEST(CopyAndPasteMakeNewPiecesWiredAmongThemselves) {
    Rig rig;
    BuildDemo(rig);
    ClickButton(rig, Action::Paste);
    CHECK(rig.Game().Message().starts_with("Nothing copied yet") && Pieces(rig) == 4);

    BoxTheLeftHalf(rig);
    std::set<std::uint64_t> originals;
    pxPoint gateAt;
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        originals.insert(piece.Get<pixie::SceneId>().value);
        if (piece.Get<Piece>().kind == PieceKind::And) {
            gateAt = piece.Get<pixie::Transform2D>().position;
        }
    }
    rig.PressWithControl(pixie::Key::C);
    CHECK(rig.Game().Message() == "Copied 3 pieces and 2 wires.");

    ClickButton(rig, Action::Paste);
    CHECK(Pieces(rig) == 7 && rig.WireCount() == 5);
    const std::vector<pixie::Entity> pasted = rig.Game().Selection(rig.world);
    CHECK(pasted.size() == 3 && rig.Game().SelectedWires(rig.world).size() == 2);
    std::set<entt::entity> pastedIds;
    for (const pixie::Entity piece : pasted) {
        CHECK(!originals.contains(piece.Get<pixie::SceneId>().value));
        pastedIds.insert(piece.Id());
        if (piece.Get<Piece>().kind == PieceKind::And) {
            CHECK(Near(piece.Get<pixie::Transform2D>().position, gateAt + pxVec2(32.0, 32.0)));
        }
    }
    for (const pixie::Entity wire : rig.Game().SelectedWires(rig.world)) {
        CHECK(pastedIds.contains(wire.Get<Wire>().from) && pastedIds.contains(wire.Get<Wire>().to));
    }

    // The next paste goes further aside.
    ClickButton(rig, Action::Paste);
    CHECK(Count(rig, PieceKind::And) == 3);
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        if (piece.Get<Piece>().kind == PieceKind::And) {
            CHECK(Near(piece.Get<pixie::Transform2D>().position, gateAt + pxVec2(64.0, 64.0)));
        }
    }

    // Ctrl + V at (400, 300): the copy's middle, (-192, 0), lands on the grid point there, (400, 304).
    rig.input.SetCursor(rig.Screen(pxPoint(400.0, 300.0)));
    rig.PressWithControl(pixie::Key::V);
    CHECK(Count(rig, PieceKind::And) == 4);
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        if (piece.Get<Piece>().kind == PieceKind::And) {
            CHECK(Near(piece.Get<pixie::Transform2D>().position, pxPoint(528.0, 304.0)));
        }
    }

    // A pasted circuit works: its sources feed its gate.
    rig.Run(120);
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        if (piece.Get<Piece>().kind == PieceKind::And) {
            CHECK(OutputOf(piece));
        }
    }
}

// Delete, Save, and Load on the toolbar do what Del, Ctrl + S, and Ctrl + O do; a click on the
// toolbar never places the chosen piece.
TEST(TheToolbarDoesWhatItsKeysDo) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    rig.Press(pixie::Key::Escape);
    CHECK(rig.Game().Selection(rig.world).empty());

    ClickButton(rig, Action::Delete);
    CHECK(rig.Game().Message() == "Nothing is selected to delete." && Pieces(rig) == 4);

    // Save asks for a name, and Esc gives up; Load opens the menu of saves, and a click elsewhere
    // closes it.
    ClickButton(rig, Action::Save);
    CHECK(rig.Game().IsNaming());
    rig.Press(pixie::Key::Escape);
    CHECK(rig.Game().Message() == "Not saved.");
    ClickButton(rig, Action::Load);
    CHECK(rig.Game().IsLoadMenuOpen());
    rig.Click(rig.Screen(pxPoint(600.0, 300.0)));
    CHECK(!rig.Game().IsLoadMenuOpen() && Pieces(rig) == 4);

    rig.Click(rig.Screen(lamp.Get<pixie::Transform2D>().position));
    ClickButton(rig, Action::Delete);
    CHECK(!lamp.IsAlive() && Pieces(rig) == 3 && rig.WireCount() == 2);

    // New empties the circuit.
    ClickButton(rig, Action::New);
    CHECK(Pieces(rig) == 0 && rig.WireCount() == 0);

    // With a piece chosen, a click on a button, or between buttons, places nothing.
    rig.Press(pixie::Key::Num3);
    ClickButton(rig, Action::Copy);
    const pxRect copy = Sandbox::ButtonRect(Action::Copy);
    rig.Click(pxPoint(copy.x - 3.0, copy.y + 4.0));
    CHECK(Pieces(rig) == 0 && rig.Game().Tool() == PieceKind::And);
}
