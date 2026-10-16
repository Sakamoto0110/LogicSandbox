#include "Check.hpp"
#include "Rig.hpp"

#include "Chips.hpp"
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

// A template's inputs are its power sources and In ports, and its outputs its lamps and Out ports:
// the pins its chip will have.
TEST(ATemplateCountsItsInputsAndOutputs) {
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    BoxTheLeftHalf(rig);
    // Two sources and the gate.
    PinCounts counts = CountPins(rig.world, rig.Game().Selection(rig.world));
    CHECK(counts.inputs == 2 && counts.outputs == 0);

    // The gate and the lamp.
    const std::vector<pixie::Entity> right = {First(rig, PieceKind::And), lamp};
    counts = CountPins(rig.world, right);
    CHECK(counts.inputs == 0 && counts.outputs == 1);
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
    CHECK(rig.Game().Message() == "Template \"half A-1\" saved: 2 inputs, 0 outputs.");
    CHECK(std::filesystem::is_regular_file(Folder() / "half A-1.json"));

    const std::vector<TemplateInfo> templates = ListTemplates(Folder());
    CHECK(templates.size() == 1);
    CHECK(templates.front().name == "half A-1" && templates.front().inputs == 2 && templates.front().outputs == 0);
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

// A placed template is a chip at the point, with a pin per port; its content, under new scene IDs,
// lies inside it, wired among itself, and works.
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
    CHECK(placed.size() == 1 && Pieces(rig) == 8 && rig.WireCount() == 5);
    const pixie::Entity chip = placed.front();
    CHECK(chip.Get<Piece>().kind == PieceKind::Chip && chip.Get<Piece>().inputs == 2 && chip.Get<Piece>().outputs == 0);
    CHECK(chip.Get<Chip>().name == "and" && chip.Get<pixie::Transform2D>().position == pxPoint(400.0, 304.0));

    const std::vector<pixie::Entity> content = ContentsOf(rig.world, chip);
    CHECK(content.size() == 5);
    std::set<entt::entity> ids;
    for (const pixie::Entity e : content) {
        ids.insert(e.Id());
        CHECK(e.Get<Inside>().chip == chip.Id() && !Sandbox::PieceAt(rig.world, rig.camera, rig.Screen(e.Get<pixie::Transform2D>().position)).Has<Inside>());
    }
    pixie::Entity gate;
    for (const pixie::Entity e : content) {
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
    // Inside the chip, its sources are its inputs: unwired, they read 0, whatever their switch.
    rig.Run(120);
    CHECK(gate && !OutputOf(gate));
    // Two sources outside, on, into its two pins: the gate inside gives 1.
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(200.0, 240.0));
    const pixie::Entity b = CreatePiece(rig.world, PieceKind::Power, pxPoint(200.0, 368.0));
    CreateWire(rig.world, a, chip, 0, {});
    CreateWire(rig.world, b, chip, 1, {});
    rig.Run(120);
    CHECK(OutputOf(gate));
}

// Tab shows the templates by name; 1 to 9 and a click on a slot choose one, whose slot says its name,
// inputs, and outputs; a click on empty space places it at the mouse, again at the next click, until
// Esc puts it down; 0 opens the menu of all, whose rows choose too; Tab goes back to the pieces.
TEST(TheTemplatesPagePlacesTemplates) {
    NoTemplates();
    Rig rig;
    BuildDemo(rig);
    BoxTheLeftHalf(rig);
    rig.Press(pixie::Key::T);
    Type(rig, {pixie::Key::B, pixie::Key::E, pixie::Key::T, pixie::Key::A, pixie::Key::Enter});
    // The gate and the lamp, as "and lamp".
    rig.Press(pixie::Key::Escape);
    rig.Click(rig.Screen(First(rig, PieceKind::And).Get<pixie::Transform2D>().position));
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.Click(rig.Screen(First(rig, PieceKind::Lamp).Get<pixie::Transform2D>().position));
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
    rig.Press(pixie::Key::T);
    Type(rig, {pixie::Key::A, pixie::Key::N, pixie::Key::D, pixie::Key::Space, pixie::Key::L, pixie::Key::A, pixie::Key::M, pixie::Key::P,
               pixie::Key::Enter});
    rig.Press(pixie::Key::Escape);

    rig.Press(pixie::Key::Tab);
    CHECK(rig.Game().CurrentPage() == Page::Templates);
    const std::vector<TemplateInfo>& templates = rig.Game().Templates();
    CHECK(templates.size() == 2 && templates[0].name == "and lamp" && templates[1].name == "beta");
    CHECK(rig.Game().SlotLabel(0) == "and lamp: 0 inputs, 1 output  (1)");
    CHECK(rig.Game().SlotLabel(1) == "beta: 2 inputs, 0 outputs  (2)");
    CHECK(rig.Game().SlotLabel(2).empty() && rig.Game().SlotLabel(Sandbox::kMenuSlot) == "All templates  (0)");

    // Key 2 chooses "beta"; two clicks place it twice, as chips (each with three pieces inside), each
    // selected after placing.
    rig.Press(pixie::Key::Num2);
    CHECK(rig.Game().TemplateTool() == 1u && !rig.Game().Tool());
    rig.Click(rig.Screen(pxPoint(400.0, 300.0)));
    CHECK(Pieces(rig) == 8 && rig.Game().Message() == "Placed \"beta\".");
    CHECK(rig.Game().Selection(rig.world).size() == 1 && rig.Game().Selection(rig.world).front().Get<Piece>().kind == PieceKind::Chip);
    rig.Click(rig.Screen(pxPoint(400.0, -300.0)));
    CHECK(Pieces(rig) == 12 && rig.Game().TemplateTool() == 1u);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().TemplateTool());

    // A click on the first slot chooses "and lamp"; key 0 opens the menu, whose second row chooses
    // "beta" and closes it.
    const pxRect slot = Sandbox::SlotRect(0);
    rig.Click(pxPoint(slot.x + slot.width * 0.5, slot.y + slot.height * 0.5));
    CHECK(rig.Game().TemplateTool() == 0u);
    rig.Press(pixie::Key::Num0);
    CHECK(rig.Game().IsMenuOpen());
    const pxRect row = Sandbox::MenuRowRect(1);
    rig.Click(pxPoint(row.x + 20.0, row.y + row.height * 0.5));
    CHECK(!rig.Game().IsMenuOpen() && rig.Game().TemplateTool() == 1u);
    CHECK(Pieces(rig) == 12);

    // Tab goes back: key 3 is the AND gate again, and the template is put down.
    rig.Press(pixie::Key::Tab);
    rig.Press(pixie::Key::Num3);
    CHECK(rig.Game().CurrentPage() == Page::Pieces && rig.Game().Tool() == PieceKind::And && !rig.Game().TemplateTool());
}

// With no templates, the page's slots choose nothing, and the menu is empty.
TEST(AnEmptyTemplatesPageChoosesNothing) {
    NoTemplates();
    Rig rig;
    rig.Press(pixie::Key::Tab);
    CHECK(rig.Game().Templates().empty());
    rig.Press(pixie::Key::Num1);
    CHECK(!rig.Game().TemplateTool() && !rig.Game().Tool());
    rig.Press(pixie::Key::Num0);
    CHECK(rig.Game().IsMenuOpen());
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().IsMenuOpen());
}

// A lone piece the hotbar already gives is no template: T says so before a name is asked for, and
// SaveTemplate writes nothing. Two pieces, or a chip, are.
TEST(ALonePrimitiveIsNoTemplate) {
    NoTemplates();
    Rig rig;
    const pixie::Entity gate = rig.Place(PieceKind::And, pxPoint(0.0, 0.0));
    const pixie::Entity port = rig.Place(PieceKind::In, pxPoint(-160.0, 0.0));
    for (const pixie::Entity lone : {gate, port}) {
        rig.Click(rig.Screen(lone.Get<pixie::Transform2D>().position));
        CHECK(rig.Game().Selection(rig.world).size() == 1);
        rig.Press(pixie::Key::T);
        CHECK(!rig.Game().IsNaming() && rig.Game().Message().find("Not saved") != std::string::npos);
        const std::vector<pixie::Entity> one = {lone};
        const SaveReport report = SaveTemplate(rig.world, rig.types, one, "lone", Folder());
        CHECK(!report.ok && !std::filesystem::exists(Folder() / "lone.json"));
    }
    CHECK(rig.Game().Message().find("input port") != std::string::npos);

    // With both selected, T asks for a name.
    rig.Click(rig.Screen(gate.Get<pixie::Transform2D>().position));
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.Click(rig.Screen(port.Get<pixie::Transform2D>().position));
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
    CHECK(rig.Game().Selection(rig.world).size() == 2);
    rig.Press(pixie::Key::T);
    CHECK(rig.Game().IsNaming());
    rig.Press(pixie::Key::Escape);
    NoTemplates();
}
