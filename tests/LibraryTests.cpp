#include "Adder.hpp"
#include "Check.hpp"
#include "Rig.hpp"

#include "Chips.hpp"
#include "Library.hpp"

#include "pixie/runtime/Scene.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

std::filesystem::path Saves() {
    return SavesFolder("LogicSandbox");
}

std::filesystem::path Templates() {
    return TemplatesFolder("LogicSandbox");
}

void NoSaves() {
    std::error_code error;
    std::filesystem::remove_all(Saves(), error);
    std::filesystem::remove_all(Templates(), error);
}

std::string Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

int Pieces(Rig& rig) {
    int count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++count; });
    return count;
}

// The number the adder's lights at the top show: S0 to S7, and Cout as 256.
int TopSum(Rig& rig) {
    int sum = 0;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind != PieceKind::Out || e.Has<Inside>() || !OutputOf(e)) {
            return;
        }
        sum += p.label == "Cout" ? 256 : (p.label.size() == 2 && p.label[0] == 'S' ? 1 << (p.label[1] - '0') : 0);
    });
    return sum;
}

void Control(Rig& rig, pixie::Key key) {
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftControl), true);
    rig.Press(key);
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftControl), false);
}

// Opens the Load menu and clicks the save named `name` (its bundle, with `bundle`).
void LoadByMenu(Rig& rig, std::string_view name, bool bundle) {
    Control(rig, pixie::Key::O);
    CHECK(rig.Game().IsLoadMenuOpen());
    const std::vector<SaveInfo>& saves = rig.Game().Saves();
    for (std::size_t i = 0; i < saves.size(); ++i) {
        if (saves[i].name == name && saves[i].bundle == bundle) {
            const pxRect r = Sandbox::MenuRowRect(static_cast<int>(i));
            rig.Click(pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5));
            return;
        }
    }
    CHECK(false);
}

// The 8-bit adder's demo, adding 100 and 55, saved whole as "adder demo".
void SaveAdderDemo(Rig& rig) {
    NoSaves();
    CHECK(adder::BuildAll(Templates()));
    adder::BuildDemo8(rig, Templates());
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "adder demo", Saves()).ok);
}

} // namespace

// A save writes the circuit, every circuit under it down to the gates, each once, its chips empty but
// for their names, and a bundle holding them all.
TEST(SavingWritesEveryCircuitOnceAndABundle) {
    Rig rig;
    SaveAdderDemo(rig);
    const std::filesystem::path circuits = Saves() / "circuits";
    for (const char* name : {"adder demo", "adder 8", "full adder", "half adder"}) {
        CHECK(std::filesystem::is_regular_file(circuits / (std::string(name) + ".json")));
    }
    CHECK(std::filesystem::is_regular_file(Saves() / "bundles" / "adder demo.json"));

    // The full adder's file holds its own level: three In ports, two empty half adders, an OR, two Out
    // ports, and the wires between them, and none of the half adders' gates.
    const std::string full = Read(circuits / "full adder.json");
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(full);
    const auto fields = nlohmann::json::parse(meta.meta);
    CHECK(meta.ok && fields["pieces"] == 8 && fields["whole"] == false && fields["uses"] == nlohmann::json::array({"half adder"}));
    CHECK(meta.entityCount == static_cast<std::size_t>(fields["pieces"].get<int>() + fields["wires"].get<int>()));
    const auto demo = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(circuits / "adder demo.json")).meta);
    CHECK(demo["whole"] == true && demo["uses"] == nlohmann::json::array({"adder 8"}));

    const auto bundle = nlohmann::json::parse(Read(Saves() / "bundles" / "adder demo.json"));
    CHECK(bundle["format"] == "logic-circuit-bundle" && bundle["root"] == "adder demo" && bundle["circuits"].size() == 4);

    const std::vector<SaveInfo> saves = ListSaves(Saves());
    CHECK(saves.size() == 5 && saves.back().bundle && saves.back().whole);
    NoSaves();
}

// New empties the scene; loading the save, from the library or from its bundle alone, brings back the
// same circuit, chips filled down to the gates, and it adds 100 and 55 again.
TEST(ALoadedSaveIsTheCircuitThatWasSaved) {
    Rig rig;
    SaveAdderDemo(rig);
    CHECK(adder::Settle(rig, [&] { return TopSum(rig); }) == 155);
    const int pieces = Pieces(rig);
    const int wires = rig.WireCount();

    Control(rig, pixie::Key::N);
    CHECK(Pieces(rig) == 0 && rig.WireCount() == 0);

    LoadByMenu(rig, "adder demo", false);
    CHECK(rig.Game().Message().find("Loaded") != std::string::npos);
    CHECK(Pieces(rig) == pieces && rig.WireCount() == wires);
    CHECK(adder::Settle(rig, [&] { return TopSum(rig); }) == 155);

    // The bundle needs no library.
    std::error_code error;
    std::filesystem::remove_all(Saves() / "circuits", error);
    const pxRect button = Sandbox::ButtonRect(Action::New);
    rig.Click(pxPoint(button.x + 4.0, button.y + 4.0));
    CHECK(Pieces(rig) == 0);
    LoadByMenu(rig, "adder demo", true);
    CHECK(Pieces(rig) == pieces && rig.WireCount() == wires);
    CHECK(adder::Settle(rig, [&] { return TopSum(rig); }) == 155);
    NoSaves();
}

// A circuit that names one missing from the library loads nothing, and says which.
TEST(AMissingCircuitLoadsNothing) {
    Rig rig;
    SaveAdderDemo(rig);
    std::filesystem::remove(Saves() / "circuits" / "half adder.json");
    Control(rig, pixie::Key::N);
    LoadByMenu(rig, "adder demo", false);
    CHECK(Pieces(rig) == 0 && rig.WireCount() == 0);
    CHECK(rig.Game().Message().find("half adder") != std::string::npos);
    NoSaves();
}

// A part is added in the middle of the view, selected; the circuit on screen stays.
TEST(APartLoadsInTheMiddleOfTheViewSelected) {
    NoSaves();
    Rig rig;
    const pixie::Entity lamp = BuildDemo(rig);
    pixie::Entity gate;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == PieceKind::And) {
            gate = e;
        }
    });
    const std::vector<pixie::Entity> pair = {gate, lamp};
    CHECK(SaveToLibrary(rig.world, rig.types, pair, "and lamp", Saves()).ok);
    const auto meta = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(Saves() / "circuits" / "and lamp.json")).meta);
    CHECK(meta["whole"] == false && meta["pieces"] == 2 && meta["wires"] == 1);

    rig.camera.SetCenter(pxPoint(800.0, 800.0));
    LoadByMenu(rig, "and lamp", false);
    CHECK(Pieces(rig) == 6 && rig.WireCount() == 4);
    const std::vector<pixie::Entity> selected = rig.Game().Selection(rig.world);
    CHECK(selected.size() == 2);
    pxVec2 sum(0.0, 0.0);
    for (const pixie::Entity piece : selected) {
        sum += piece.Get<pixie::Transform2D>().position - pxPoint(800.0, 800.0);
    }
    CHECK(std::abs(sum.x / 2.0) <= Sandbox::kGrid && std::abs(sum.y / 2.0) <= Sandbox::kGrid);
    NoSaves();
}

// Save refuses a lone piece before asking a name, and saves a lone chip as what it holds.
TEST(SaveRefusesALonePieceAndSavesALoneChipAsItsContent) {
    Rig rig;
    SaveAdderDemo(rig);
    pixie::Entity chip;
    pixie::Entity in;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == PieceKind::Chip && !e.Has<Inside>()) {
            chip = e;
        } else if (p.kind == PieceKind::In && !e.Has<Inside>() && !in) {
            in = e;
        }
    });
    rig.Click(rig.Screen(in.Get<pixie::Transform2D>().position));
    CHECK(rig.Game().Selection(rig.world).size() == 1);
    Control(rig, pixie::Key::S);
    CHECK(!rig.Game().IsNaming() && rig.Game().Message().find("Not saved: a lone input port") != std::string::npos);
    CHECK(WhyNotSaved(rig.world, std::vector<pixie::Entity>{in}, "save").find("lone") != std::string::npos);

    const std::vector<pixie::Entity> lone = {chip};
    CHECK(SaveToLibrary(rig.world, rig.types, lone, "my adder", Saves()).ok);
    const auto mine = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(Saves() / "circuits" / "my adder.json")).meta);
    const auto eight = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(Saves() / "circuits" / "adder 8.json")).meta);
    CHECK(mine["pieces"] == eight["pieces"] && mine["wires"] == eight["wires"] && mine["uses"] == nlohmann::json::array({"full adder"}));
    // Saving it under a name a circuit inside it already has is refused.
    CHECK(!SaveToLibrary(rig.world, rig.types, lone, "full adder", Saves()).ok);

    // With nothing selected, Save asks for a name, the last one given.
    rig.Press(pixie::Key::Escape);
    Control(rig, pixie::Key::S);
    CHECK(rig.Game().IsNaming());
    rig.Press(pixie::Key::Escape);
    CHECK(rig.Game().Message() == "Not saved.");
    NoSaves();
}
