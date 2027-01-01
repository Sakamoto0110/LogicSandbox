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
            rig.ClickSave(i);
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
// for their names, each on its shelf (the whole in circuits/, reusable logic in chips/ regardless
// of nesting), and a portable package holding them all.
TEST(SavingWritesEveryCircuitOnceAndABundle) {
    Rig rig;
    SaveAdderDemo(rig);
    CHECK(LibraryFile(Saves(), "adder demo") == Saves() / "circuits" / "adder demo.json");
    CHECK(LibraryFile(Saves(), "adder 8") == Saves() / "chips" / "adder 8.json");
    CHECK(LibraryFile(Saves(), "full adder") == Saves() / "chips" / "full adder.json");
    CHECK(LibraryFile(Saves(), "half adder") == Saves() / "chips" / "half adder.json");
    CHECK(std::filesystem::is_regular_file(Saves() / "bundles" / "adder demo.json"));

    // The full adder's file holds its own level: three In ports, two empty half adders, an OR, two Out
    // ports, and the wires between them, and none of the half adders' gates.
    const std::string full = Read(LibraryFile(Saves(), "full adder"));
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(full);
    const auto fields = nlohmann::json::parse(meta.meta);
    CHECK(meta.ok && fields["pieces"] == 8 && fields["whole"] == false && fields["uses"] == nlohmann::json::array({"half adder"}));
    CHECK(meta.entityCount == static_cast<std::size_t>(fields["pieces"].get<int>() + fields["wires"].get<int>()));
    const auto demo = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(LibraryFile(Saves(), "adder demo"))).meta);
    CHECK(demo["whole"] == true && demo["uses"] == nlohmann::json::array({"adder 8"}));

    const auto bundle = nlohmann::json::parse(Read(Saves() / "bundles" / "adder demo.json"));
    CHECK(bundle["format"] == "logic-circuit-bundle" && bundle["root"] == "adder demo" && bundle["circuits"].size() == 4);

    const std::vector<SaveInfo> saves = ListSaves(Saves());
    CHECK(saves.size() == 5 && saves.back().bundle && saves.back().whole);

    // Listing an older layout is read-only: classification does not rename or move its files.
    std::error_code error;
    std::filesystem::rename(Saves() / "chips" / "full adder.json", Saves() / "circuits" / "full adder.json", error);
    std::filesystem::create_directories(Saves() / "templates", error);
    std::filesystem::rename(Saves() / "chips" / "half adder.json", Saves() / "templates" / "half adder.json", error);
    CHECK(ListSaves(Saves()).size() == 5 && LibraryFile(Saves(), "full adder") == Saves() / "circuits" / "full adder.json");
    CHECK(LibraryFile(Saves(), "half adder") == Saves() / "templates" / "half adder.json");
    NoSaves();
}

// Leaf and nested designs share Chips; folder names do not define a player-facing type.
TEST(TheLoadMenuGroupsSavesByTheirUse) {
    Rig rig;
    SaveAdderDemo(rig);
    Control(rig, pixie::Key::O);
    CHECK(rig.Game().IsLoadMenuOpen());
    const std::vector<SaveInfo>& saves = rig.Game().Saves();
    std::optional<std::size_t> demo;
    std::optional<std::size_t> full;
    for (std::size_t i = 0; i < saves.size(); ++i) {
        if (saves[i].name == "adder demo" && !saves[i].bundle) {
            demo = i;
        }
        if (saves[i].name == "full adder") {
            full = i;
        }
    }
    CHECK(demo && full && saves[*full].shelf == "chips");
    if (!demo || !full) {
        return;
    }
    const std::optional<pxRect> circuits = rig.Game().ShelfRowRect("circuits");
    CHECK(circuits && circuits->y == Sandbox::MenuRowRect(0).y);
    CHECK(rig.Game().SaveRowRect(*demo).has_value() && !rig.Game().SaveRowRect(*full));
    const std::optional<pxRect> chips = rig.Game().ShelfRowRect("chips");
    CHECK(chips.has_value() && !rig.Game().ShelfRowRect("devices"));
    CHECK(rig.Game().GetLoadBrowser().GroupRect(LoadGroup::Packages).has_value());
    if (chips) {
        rig.Click(pxPoint(chips->x + 8.0, chips->y + 8.0));
        CHECK(rig.Game().IsLoadMenuOpen() && rig.Game().SaveRowRect(*full).has_value());
        rig.Click(pxPoint(chips->x + 8.0, chips->y + 8.0));
        CHECK(rig.Game().IsLoadMenuOpen() && !rig.Game().SaveRowRect(*full));
    }
    rig.Press(pixie::Key::Escape);
    NoSaves();
}

// A part with interface pieces at its top is a device, on the devices' shelf.
TEST(ADeviceIsSavedOnItsShelf) {
    NoSaves();
    Rig rig;
    const pixie::Entity keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(0.0, 0.0));
    const pixie::Entity display = CreatePiece(rig.world, PieceKind::Display, pxPoint(400.0, 0.0));
    const pixie::Entity wire = adder::Wire(rig, keypad, 0, display, 0);
    const std::vector<pixie::Entity> parts = {keypad, display, wire};
    const pixie::Entity device = MakeChip(rig.world, parts, "pad", pxPoint(0.0, 0.0));
    CHECK(device.Get<Chip>().device);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "pad demo", Saves()).ok);
    CHECK(LibraryFile(Saves(), "pad") == Saves() / "devices" / "pad.json");
    CHECK(LibraryFile(Saves(), "pad demo") == Saves() / "circuits" / "pad demo.json");
    NoSaves();
}

TEST(PackageMetadataDoesNotComeFromASameNamedLibraryFile) {
    NoSaves();
    Rig rig;
    BuildDemo(rig);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "same name", Saves()).ok);
    const auto file = LibraryFile(Saves(), "same name");
    auto circuit = nlohmann::json::parse(Read(file));
    circuit["meta"]["whole"] = false;
    circuit["meta"]["pieces"] = 999;
    std::ofstream(file) << circuit.dump(2);
    const auto before = Read(file);
    const auto saves = ListSaves(Saves());
    CHECK(saves.size() == 2);
    for (const auto& save : saves) {
        CHECK(save.whole == save.bundle);
        CHECK(save.pieces == (save.bundle ? 4 : 999));
        CHECK(LoadBrowser::GroupOf(save) == (save.bundle ? LoadGroup::Packages : LoadGroup::Chips));
    }
    CHECK(Read(file) == before);
    NoSaves();
}

TEST(ALegacyPackageUsesItsDeclaredRootRatherThanItsFirstCircuit) {
    NoSaves();
    Rig rig;
    BuildDemo(rig);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "z root", Saves()).ok);
    const auto path = Saves() / "bundles" / "z root.json";
    auto bundle = nlohmann::json::parse(Read(path));
    bundle.erase("meta");
    auto other = bundle["circuits"]["z root"];
    other["meta"]["name"] = "a different circuit";
    other["meta"]["whole"] = false;
    other["meta"]["pieces"] = 777;
    bundle["circuits"]["a different circuit"] = other;
    // json sorts keys: circuits now precedes root, and the unrelated circuit comes first.
    std::ofstream(path) << bundle.dump(2);
    std::error_code error;
    std::filesystem::remove(LibraryFile(Saves(), "z root"), error);
    const auto saves = ListSaves(Saves());
    CHECK(saves.size() == 1 && saves[0].bundle && saves[0].name == "z root");
    CHECK(saves[0].whole && saves[0].pieces == 4);
    NoSaves();
}

TEST(LoadingUsesTheSelectedRootFileAndRejectsAChangedReplacementMode) {
    NoSaves();
    Rig rig;
    const auto lamp = BuildDemo(rig);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "same name", Saves()).ok);
    const auto selectedPath = LibraryFile(Saves(), "same name");
    auto other = nlohmann::json::parse(Read(selectedPath));
    other["entities"] = nlohmann::json::array();
    other["meta"]["pieces"] = 0;
    other["meta"]["wires"] = 0;
    std::error_code error;
    std::filesystem::create_directories(Saves() / "templates", error);
    std::ofstream(Saves() / "templates" / "same name.json") << other.dump(2);
    SaveInfo selected;
    for (const auto& save : ListSaves(Saves())) if (save.path == selectedPath) selected = save;
    CHECK(selected.whole);
    std::vector<pixie::Entity> added;
    CHECK(LoadFromLibrary(rig.world, rig.types, selected, {0.0, 0.0}, added).ok);
    CHECK(rig.world.Registry().view<const Piece>().size() == 4 && !lamp.IsAlive());
    // A later file change must not silently change an insertion into replacement, or vice versa.
    selected.whole = false;
    const auto count = rig.world.EntityCount();
    CHECK(!LoadFromLibrary(rig.world, rig.types, selected, {0.0, 0.0}, added).ok);
    CHECK(rig.world.EntityCount() == count && added.empty());
    NoSaves();
}

TEST(LegacyDeviceClassificationDoesNotMoveItsFile) {
    NoSaves();
    Rig rig;
    const auto button = CreatePiece(rig.world, PieceKind::Button, {0.0, 0.0});
    const auto light = CreatePiece(rig.world, PieceKind::Lamp, {200.0, 0.0});
    const std::vector<pixie::Entity> selection{button, light};
    CHECK(SaveToLibrary(rig.world, rig.types, selection, "old device", Saves()).ok);
    const auto file = LibraryFile(Saves(), "old device");
    auto circuit = nlohmann::json::parse(Read(file));
    circuit["meta"].erase("device");
    std::ofstream(file) << circuit.dump(2);
    std::error_code error;
    const auto legacy = Saves() / "circuits" / "old device.json";
    std::filesystem::create_directories(legacy.parent_path(), error);
    std::filesystem::rename(file, legacy, error);
    const auto before = Read(legacy);
    bool found = false;
    for (const auto& save : ListSaves(Saves())) {
        if (save.bundle) continue;
        found = true;
        CHECK(save.device && !save.whole && LoadBrowser::GroupOf(save) == LoadGroup::Devices);
        CHECK(save.path == legacy);
    }
    CHECK(found && Read(legacy) == before && LibraryFile(Saves(), "old device") == legacy);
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
    for (const char* shelf : {"templates", "chips", "devices", "circuits"}) {
        std::filesystem::remove_all(Saves() / shelf, error);
    }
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
    std::filesystem::remove(LibraryFile(Saves(), "half adder"));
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
    CHECK(LibraryFile(Saves(), "and lamp") == Saves() / "chips" / "and lamp.json");
    const auto meta = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(LibraryFile(Saves(), "and lamp"))).meta);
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
    const auto mine = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(LibraryFile(Saves(), "my adder"))).meta);
    const auto eight = nlohmann::json::parse(pixie::ReadFragmentMeta(Read(LibraryFile(Saves(), "adder 8"))).meta);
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

// The game reopens the circuit last loaded or saved, and frames it: on its first step, not in Build
// (which the engine's player runs twice, to edit and then to play), and once.
TEST(TheGameReopensTheLastCircuit) {
    int pieces = 0;
    {
        Rig rig;
        SaveAdderDemo(rig);
        pieces = Pieces(rig);
        RememberLast(Saves(), "adder demo");
    }
    {
        Rig rig(true);
        CHECK(Pieces(rig) == 0);
        rig.Frame();
        CHECK(Pieces(rig) == pieces);
        rig.Frame();
        CHECK(Pieces(rig) == pieces);
        CHECK(rig.Game().Message().find("Reopened") != std::string::npos);
        CHECK(adder::Settle(rig, [&] { return TopSum(rig); }) == 155);
    }
    // A name no longer saved reopens nothing.
    RememberLast(Saves(), "gone");
    {
        Rig rig(true);
        rig.Frame();
        CHECK(Pieces(rig) == 0);
    }
    NoSaves();
}
