#include "Check.hpp"
#include "Rig.hpp"

#include "Saves.hpp"

#include "pixie/runtime/Scene.hpp"

#include <filesystem>
#include <set>

namespace {

std::filesystem::path Folder() {
    return TemplatesFolder("LogicSandbox");
}

void NoTemplates() {
    std::error_code error;
    std::filesystem::remove_all(Folder(), error);
}

pixie::Entity First(Rig& rig, PieceKind kind) {
    pixie::Entity found;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == kind && !found) {
            found = e;
        }
    });
    return found;
}

int Pieces(Rig& rig) {
    int count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++count; });
    return count;
}

// The demo's two sources and its gate.
void BoxTheLeftHalf(Rig& rig) {
    rig.DragTo(rig.Screen(pxPoint(-320.0, -128.0)), rig.Screen(pxPoint(0.0, 128.0)));
}

void Type(Rig& rig, std::initializer_list<pixie::Key> keys) {
    for (const pixie::Key key : keys) {
        rig.Press(key);
    }
}

} // namespace

// A template's inputs are the input pins not fed from inside it, and its outputs the output pins
// that feed nothing inside it.
TEST(ATemplateCountsItsInputsAndOutputs) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    BoxTheLeftHalf(rig);
    // The sources feed the gate inside; the gate feeds the lamp, outside.
    PinCounts counts = CountPins(rig.world, rig.Game().Selection(rig.world));
    CHECK(counts.inputs == 0 && counts.outputs == 1);

    // The gate and the lamp: the gate's two inputs come from outside, and its output feeds the lamp.
    const std::vector<pixie::Entity> right = {First(rig, PieceKind::And), lamp};
    counts = CountPins(rig.world, right);
    CHECK(counts.inputs == 2 && counts.outputs == 0);
}

// T, with pieces selected, asks for a name; the keys type it (and choose or remove nothing), Enter
// saves the template with its name and counts in its meta.
TEST(TypingANameMakesATemplate) {
    NoTemplates();
    Rig rig;
    BuildDemo(rig);
    BoxTheLeftHalf(rig);
    rig.Press(pixie::Key::T);
    CHECK(rig.Game().IsNaming());

    Type(rig, {pixie::Key::H, pixie::Key::A, pixie::Key::L, pixie::Key::L, pixie::Key::Backspace, pixie::Key::F, pixie::Key::Space});
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.Press(pixie::Key::A);
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
    Type(rig, {pixie::Key::Minus, pixie::Key::Num1, pixie::Key::Delete});
    CHECK(rig.Game().TypedName() == "half A-1");
    CHECK(!rig.Game().Tool() && Pieces(rig) == 4);

    rig.Press(pixie::Key::Enter);
    CHECK(!rig.Game().IsNaming());
    CHECK(rig.Game().Message() == "Template \"half A-1\" saved: 0 inputs, 1 output.");
    CHECK(std::filesystem::is_regular_file(Folder() / "half A-1.json"));

    const std::vector<TemplateInfo> templates = ListTemplates(Folder());
    CHECK(templates.size() == 1);
    CHECK(templates.front().name == "half A-1" && templates.front().inputs == 0 && templates.front().outputs == 1);
    CHECK(templates.front().pieces == 3 && templates.front().wires == 2);
}

// Without a selection, T says so; an empty name is refused; Esc gives up without a file.
TEST(ATemplateNeedsPiecesAndAName) {
    NoTemplates();
    Rig rig;
    BuildDemo(rig);
    rig.Press(pixie::Key::Escape);
    rig.Press(pixie::Key::T);
    CHECK(!rig.Game().IsNaming() && rig.Game().Message() == "Select pieces to make a template first.");

    BoxTheLeftHalf(rig);
    const pxRect button = Sandbox::ButtonRect(Action::Template);
    rig.Click(pxPoint(button.x + button.width * 0.5, button.y + button.height * 0.5));
    CHECK(rig.Game().IsNaming());
    rig.Press(pixie::Key::Enter);
    CHECK(rig.Game().IsNaming() && rig.Game().Message() == "Type the template's name first.");
    rig.Press(pixie::Key::X);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().IsNaming() && rig.Game().Message() == "No template made.");
    CHECK(ListTemplates(Folder()).empty());
}

// A placed template gets new scene IDs, keeps its wires among its new pieces, sits with its middle
// at the point, and works.
TEST(APlacedTemplateIsANewWorkingCircuit) {
    NoTemplates();
    Rig rig;
    BuildDemo(rig);
    BoxTheLeftHalf(rig);
    std::set<std::uint64_t> originals;
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        originals.insert(piece.Get<pixie::SceneId>().value);
    }
    rig.Press(pixie::Key::T);
    Type(rig, {pixie::Key::A, pixie::Key::N, pixie::Key::D, pixie::Key::Enter});
    CHECK(ListTemplates(Folder()).size() == 1);

    const std::vector<pixie::Entity> placed = PlaceTemplate(rig.world, rig.types, Folder() / "and.json", pxPoint(400.0, 300.0));
    CHECK(placed.size() == 5 && Pieces(rig) == 7 && rig.WireCount() == 5);
    std::set<entt::entity> ids;
    for (const pixie::Entity e : placed) {
        ids.insert(e.Id());
    }
    pixie::Entity gate;
    for (const pixie::Entity e : placed) {
        if (const auto* piece = e.TryGet<Piece>()) {
            CHECK(!originals.contains(e.Get<pixie::SceneId>().value));
            if (piece->kind == PieceKind::And) {
                gate = e;
            }
        }
        if (const auto* wire = e.TryGet<Wire>()) {
            CHECK(ids.contains(wire->from) && ids.contains(wire->to));
        }
    }
    // The middle of (-256, -64), (-256, 64), and (-64, 0) is (-192, 0); it lands on (400, 304).
    CHECK(gate && gate.Get<pixie::Transform2D>().position == pxPoint(528.0, 304.0));
    rig.Run(120);
    CHECK(OutputOf(gate));
}
