#include "Adder.hpp"
#include "Check.hpp"
#include "Library.hpp"
#include "PieceMenu.hpp"
#include "pixie/runtime/Scene.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <unordered_map>

namespace {
pxPoint Middle(pxRect rect) { return {rect.x + rect.width / 2, rect.y + rect.height / 2}; }
std::string Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
void TypeNumber(Rig& rig, std::string_view number) {
    for (const char digit : number) rig.Press(digit == '.' ? pixie::Key::Period :
        static_cast<pixie::Key>(static_cast<int>(pixie::Key::Num0) + digit - '0'));
}
}

TEST(StarterLibraryContainsOnlyTwoChipsAndNeverOverwritesAnExistingRoot) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "starter-init-test";
    CHECK(InitializeStarterLibrary(folder).ok);
    const auto saves = ListSaves(folder);
    CHECK(saves.size() == 2);
    for (const auto& save : saves) CHECK(!save.bundle && !save.whole && !save.device && save.shelf == "chips");
    CHECK(LibraryFile(folder, "half adder").filename() == "half adder.json");
    const auto full = LibraryFile(folder, "full adder");
    CHECK(Read(full).find("half adder") != std::string::npos);
    std::ofstream(full, std::ios::app | std::ios::binary) << "\n ";
    const auto edited = Read(full);
    std::filesystem::remove(LibraryFile(folder, "half adder"));
    CHECK(InitializeStarterLibrary(folder).ok && Read(full) == edited);
    CHECK(ListSaves(folder).size() == 1);
    const auto empty = folder.parent_path() / "starter-existing-empty-test";
    std::filesystem::create_directory(empty);
    CHECK(InitializeStarterLibrary(empty).ok && std::filesystem::is_empty(empty));
}

TEST(StarterChipFilesPlaceWithNestedContentsAndMatchBothTruthTables) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "starter-truth-test";
    CHECK(InitializeStarterLibrary(folder).ok);
    for (const auto name : {"half adder", "full adder"}) {
        Rig rig;
        const auto placed = PlaceTemplate(rig.world, rig.types, LibraryFile(folder, name), {0, 0});
        CHECK(placed.size() == 1);
        if (placed.empty()) continue;
        const auto chip = placed.front();
        const bool full = std::string_view(name) == "full adder";
        const auto ports = PortsOf(rig.world, chip);
        CHECK(ports.inputs.size() == (full ? 3 : 2) && ports.outputs.size() == 2);
        int nested = 0;
        for (const auto inner : ContentsOf(rig.world, chip)) if (inner.Has<Chip>()) ++nested;
        CHECK(nested == (full ? 2 : 0));
        std::vector<pixie::Entity> inputs;
        const auto geometry = *GeometryOf(chip);
        for (std::size_t pin = 0; pin < geometry.inputs.size(); ++pin) {
            const auto end = geometry.inputs[pin].end;
            inputs.push_back(CreatePiece(rig.world, PieceKind::In, {end.x - 128, end.y}));
            CHECK(CreateWire(rig.world, inputs.back(), chip, static_cast<int>(pin), {}).IsAlive());
        }
        RouteAllWires(rig.world, true);
        for (int value = 0; value < (full ? 8 : 4); ++value) {
            for (std::size_t pin = 0; pin < inputs.size(); ++pin) {
                inputs[pin].Get<Piece>().on = ((value >> pin) & 1) != 0;
                MarkPieceDirty(inputs[pin]);
            }
            rig.Run(180);
            const int total = (value & 1) + ((value >> 1) & 1) + (full ? (value >> 2) & 1 : 0);
            CHECK(OutputOf(chip, 0) == ((total & 1) != 0));
            CHECK(OutputOf(chip, 1) == (total >= 2));
        }
    }
}

TEST(RevealedStarterWiresAnimateWithoutChangingSealedSignals) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "starter-animation-test";
    CHECK(InitializeStarterLibrary(folder).ok);
    for (const auto name : {"half adder", "full adder"}) {
        Rig visible;
        Rig hidden;
        pixie::Entity visibleChip;
        for (Rig* rig : {&visible, &hidden}) {
            const auto placed = PlaceTemplate(rig->world, rig->types, LibraryFile(folder, name), {0, 0});
            CHECK(placed.size() == 1);
            if (placed.empty()) return;
            const auto chip = placed.front();
            const auto source = CreatePiece(rig->world, PieceKind::In, {-400, 0});
            source.Get<Piece>().on = false;
            CreateWire(rig->world, source, chip, 0, {});
            rig->Run(30);
            if (rig == &visible) {
                visibleChip = chip;
                std::vector<pixie::Entity> chips;
                rig->world.Each<const Chip>([&](pixie::Entity e, const Chip&) { chips.push_back(e); });
                for (const auto nested : chips) RevealChip(rig->world, nested, true);
                PlaceContents(rig->world, nullptr);
            }
            rig->Game().GetPanel().SetSignalSpeed(Panel::kMinSpeed);
            source.Get<Piece>().on = true;
            MarkPieceDirty(source);
        }
        int partialFrames = 0;
        int smoothFrames = 0;
        std::unordered_map<entt::entity, double> previousFill;
        for (int frame = 0; frame < 1000; ++frame) {
            visible.Run(1);
            hidden.Run(1);
            auto& other = hidden.world.Registry();
            for (const auto [id, state] : visible.world.Registry().view<const PieceState>().each()) {
                const auto& expected = other.get<PieceState>(id);
                CHECK(state.outputs == expected.outputs && state.dirty == expected.dirty);
            }
            for (const auto [id, state] : visible.world.Registry().view<const WireState>().each()) {
                const auto& expected = other.get<WireState>(id);
                CHECK(state.sent == expected.sent && state.arrived == expected.arrived);
                CHECK(state.front == expected.front && state.pending.size() == expected.pending.size());
                for (std::size_t i = 0; i < state.pending.size(); ++i) {
                    CHECK(state.pending[i].at == expected.pending[i].at && state.pending[i].value == expected.pending[i].value);
                }
                const auto entity = visible.world.Wrap(id);
                if (!entity.Has<Inside>()) continue;
                const double fill = entity.Get<pixie::Path>().fill;
                if (fill > 0.0 && fill < 1.0) {
                    ++partialFrames;
                    if (previousFill.contains(id) && fill > previousFill[id]) ++smoothFrames;
                }
                previousFill[id] = fill;
            }
        }
        CHECK(partialFrames > 20 && smoothFrames > 20);
        CHECK(OutputOf(visibleChip, 0) && !OutputOf(visibleChip, 1));
    }
}

TEST(StarterPortsDockToWallsAcrossResizeRotationAndNesting) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "starter-wall-test";
    CHECK(InitializeStarterLibrary(folder).ok);
    for (const auto name : {"half adder", "full adder"}) {
        Rig rig;
        const auto placed = PlaceTemplate(rig.world, rig.types, LibraryFile(folder, name), {32, 48});
        CHECK(placed.size() == 1);
        if (placed.empty()) return;
        const auto root = placed.front();
        std::unordered_map<entt::entity, pxPoint> original;
        for (const auto [id, inside] : rig.world.Registry().view<const Inside>().each()) original[id] = inside.position;
        for (const auto dimensions : {pxVec2(800, 360), pxVec2(1000, 220), pxVec2(400, 600), pxVec2(800, 360)}) {
            ResizeChip(rig.world, root, dimensions.x, dimensions.y);
            auto& transform = root.Get<pixie::Transform2D>();
            transform.rotation += 0.4;
            transform.scale.x = -transform.scale.x;
            RevealChip(rig.world, root, true);
            PlaceContents(rig.world, nullptr);
            int docked = 0;
            for (const auto [id, inside, piece] : rig.world.Registry().view<const Inside, const Piece>().each()) {
                if (inside.port < 0) continue;
                const auto entity = rig.world.Wrap(id);
                const auto parent = rig.world.Wrap(inside.chip);
                const auto geometry = *GeometryOf(parent);
                const auto& pins = IsInputPort(piece.kind) ? geometry.inputs : geometry.outputs;
                CHECK(static_cast<std::size_t>(inside.port) < pins.size());
                if (static_cast<std::size_t>(inside.port) >= pins.size()) continue;
                const auto wall = pins[static_cast<std::size_t>(inside.port)].base;
                const auto body = GeometryOf(entity)->body;
                const auto at = IsInputPort(piece.kind) ? pxPoint::Lerp(body[0], body[3], 0.5) : pxPoint::Lerp(body[1], body[2], 0.5);
                CHECK(std::hypot(at.x - wall.x, at.y - wall.y) < 1e-6);
                ++docked;
            }
            CHECK(docked >= 4);
            for (const auto [id, inside] : rig.world.Registry().view<const Inside>().each()) CHECK(inside.position == original[id]);
            for (const auto [id, wire, inside, path, transformOfWire] :
                 rig.world.Registry().view<const Wire, const Inside, const pixie::Path, const pixie::Transform2D>().each()) {
                (void)id;
                (void)inside;
                const auto from = GeometryOf(rig.world.Wrap(wire.from))->Output(static_cast<std::size_t>(wire.fromPin));
                const auto to = GeometryOf(rig.world.Wrap(wire.to))->inputs[static_cast<std::size_t>(wire.toPin)];
                CHECK(from && !path.points.empty());
                if (!from || path.points.empty()) continue;
                const auto first = BoxPoint(transformOfWire, path.points.front());
                const auto last = BoxPoint(transformOfWire, path.points.back());
                CHECK(std::hypot(first.x - from->end.x, first.y - from->end.y) < 1e-6);
                CHECK(std::hypot(last.x - to.end.x, last.y - to.end.y) < 1e-6);
            }
        }
    }
}

TEST(StarterPaletteRemovesOnlyKeypadPinpadAndSplitterWhileLegacyScenesStillRead) {
    CHECK(Sandbox::kHotbar.size() == 20);
    Rig rig;
    std::vector<pixie::Entity> legacy;
    for (const auto kind : {PieceKind::Keypad, PieceKind::Pinpad, PieceKind::Splitter}) {
        CHECK(std::find(Sandbox::kHotbar.begin(), Sandbox::kHotbar.end(), kind) == Sandbox::kHotbar.end());
        legacy.push_back(CreatePiece(rig.world, kind, {0, 0}));
    }
    for (int index = 0; index < kPieceKindCount; ++index) {
        const auto kind = static_cast<PieceKind>(index);
        if (kind == PieceKind::Keypad || kind == PieceKind::Pinpad || kind == PieceKind::Splitter || kind == PieceKind::Chip) continue;
        CHECK(std::find(Sandbox::kHotbar.begin(), Sandbox::kHotbar.end(), kind) != Sandbox::kHotbar.end());
    }
    pixie::World loaded;
    const auto read = pixie::ReadEntities(loaded, rig.types, pixie::WriteEntities(rig.world, rig.types, legacy), pixie::SceneIds::New);
    CHECK(read.ok && read.entities.size() == 3);
    for (const auto entity : read.entities) CHECK(entity.Has<Piece>());
}

TEST(PieceMenuBusWidthCleansConnectionsAndWakesDisconnectedDestinations) {
    Rig rig;
    const auto power = CreatePiece(rig.world, PieceKind::Power, {-300, 0});
    const auto pack = CreatePiece(rig.world, PieceKind::Pack, {-150, 0});
    const auto unpack = CreatePiece(rig.world, PieceKind::Unpack, {150, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {320, 0});
    const auto retained = CreateWire(rig.world, power, pack, 0, {});
    const auto removed = CreateWire(rig.world, power, pack, 7, {});
    const auto bus = CreateWire(rig.world, pack, unpack, 0, {});
    const auto highBit = CreateWire(rig.world, unpack, lamp, 0, {}, 7);
    rig.Run(30);
    CHECK(OutputOf(unpack, 7) && OutputOf(lamp));
    CHECK(ConfigureBusWidth(rig.world, pack, 4));
    CHECK(retained.IsAlive() && !removed.IsAlive() && !bus.IsAlive());
    rig.Run(30);
    CHECK(!OutputOf(unpack, 7) && !OutputOf(lamp));
    CHECK(ConfigureBusWidth(rig.world, unpack, 4) && !highBit.IsAlive());
    CHECK(!ConfigureBusWidth(rig.world, pack, 17) && pack.Get<Piece>().inputs == 4);
    // Compatibility is separate from player editing: loading a legacy width does not clamp it.
    pack.Get<Piece>().inputs = 32;
    CHECK(InputPins(pack.Get<Piece>()) == 32);
    PieceMenu menu;
    CHECK(menu.Open(pack, {0, 0}, {1280, 720}));
    menu.Close();
    CHECK(pack.Get<Piece>().inputs == 32);
}

TEST(PieceMenuClockValidatesCancelsAndCountsCompletePulses) {
    Rig rig;
    const auto clock = rig.Place(PieceKind::Clock, {0, 0});
    rig.Click(rig.Screen({0, 0}), pixie::MouseButton::Right);
    CHECK(rig.Game().GetPieceMenu().IsOpen());
    TypeNumber(rig, "37");
    rig.Press(pixie::Key::Enter);
    CHECK(rig.Game().GetPieceMenu().IsOpen() && clock.Get<Piece>().period == 0.5);
    rig.Press(pixie::Key::Escape);
    rig.Click(rig.Screen({0, 0}), pixie::MouseButton::Right);
    TypeNumber(rig, "5");
    rig.Press(pixie::Key::Enter);
    CHECK(!rig.Game().GetPieceMenu().IsOpen() && std::abs(clock.Get<Piece>().period - 0.1) < 1e-12);
    bool previous = OutputOf(clock);
    int rises = 0;
    for (int step = 0; step < 300; ++step) {
        rig.Run(1);
        const bool level = OutputOf(clock);
        if (level && !previous) ++rises;
        previous = level;
    }
    CHECK(rises >= 24 && rises <= 26);
    CHECK(!ConfigureClockRate(clock, std::numeric_limits<double>::infinity()));
    CHECK(!ConfigureClockRate(clock, 0) && !ConfigureClockRate(clock, 31));
    const auto text = pixie::WriteEntities(rig.world, rig.types, std::vector{clock});
    pixie::World loaded;
    const auto read = pixie::ReadEntities(loaded, rig.types, text, pixie::SceneIds::New);
    CHECK(read.ok && std::abs(read.entities.front().Get<Piece>().period - 0.1) < 1e-12);
}

TEST(PieceMenuCapturesEditingAndCameraAndClampsBusKeyboardEdits) {
    Rig rig;
    const auto pack = rig.Place(PieceKind::Pack, {0, 0});
    rig.Click(rig.Screen({0, 0}), pixie::MouseButton::Right);
    auto& menu = rig.Game().GetPieceMenu();
    CHECK(menu.IsOpen());
    const double zoom = rig.camera.Zoom();
    rig.input.AddScroll({0, 2});
    rig.Press(pixie::Key::R);
    rig.PressWithControl(pixie::Key::N);
    rig.Press(pixie::Key::Space);
    CHECK(pack.IsAlive() && pack.Get<pixie::Transform2D>().rotation == 0 && rig.camera.Zoom() == zoom);
    CHECK(!rig.Game().GetPanel().Paused());
    TypeNumber(rig, "16");
    rig.Click(Middle(menu.ApplyRect()));
    CHECK(!menu.IsOpen() && pack.Get<Piece>().inputs == 16);
    rig.Game().SelectOnly(std::vector{pack});
    rig.Press(pixie::Key::Equal);
    CHECK(pack.Get<Piece>().inputs == 16);
    rig.Click(rig.Screen({0, 0}), pixie::MouseButton::Right);
    TypeNumber(rig, "3");
    rig.Click({1200, 650});
    CHECK(!menu.IsOpen() && pack.Get<Piece>().inputs == 16 && rig.world.Registry().view<const Piece>().size() == 1);
    CHECK(menu.Open(pack, {1270, 710}, {1280, 720}));
    CHECK(menu.Bounds().x >= 0 && menu.Bounds().x + menu.Bounds().width <= 1280);
    CHECK(menu.Bounds().y + menu.Bounds().height <= 720);
    menu.Close();
}

TEST(StarterProjectInitializesOnceAndReusesTheTwoChipFilesOnItsPalette) {
    const auto root = SavesFolder("LogicSandbox");
    CHECK(root.filename() == "saves-v2" && TemplatesFolder("LogicSandbox").filename() == "templates-v2");
    // This root belongs to TestMain's process-specific temporary user data, never the player's.
    std::filesystem::remove_all(root);
    Rig rig(false, true);
    rig.Frame();
    CHECK(ListSaves(root).size() == 2 && rig.Game().Templates().size() == 2);
    CHECK(!LastSaved(root) && rig.world.Registry().view<const Piece>().size() == 0);
    for (const auto& item : rig.Game().Templates()) CHECK(item.path == LibraryFile(root, item.name));
    rig.Press(pixie::Key::Tab);
    rig.Press(pixie::Key::Num1);
    rig.Click(rig.Screen({0, 0}));
    CHECK(rig.Game().Message().find("Placed") != std::string::npos);
    CHECK(!rig.Game().Selection(rig.world).empty());
    const auto full = root / "chips" / "full adder.json";
    std::ofstream(full, std::ios::app | std::ios::binary) << "\n ";
    const auto edited = Read(full);
    Rig reopened(false, true);
    reopened.Frame();
    CHECK(Read(full) == edited && reopened.Game().Templates().size() == 2);
    std::filesystem::remove_all(root);
}
