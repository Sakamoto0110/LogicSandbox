#include "Check.hpp"
#include "Rig.hpp"
#include "Chips.hpp"
#include "Library.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iterator>
#include <set>

namespace {
pxPoint Middle(const pxRect& r) { return {r.x + r.width * 0.5, r.y + r.height * 0.5}; }
std::string Read(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void Button(Rig& rig, Action action) { rig.Click(Middle(Sandbox::ButtonRect(action))); }
void Type(Rig& rig, std::string_view name) {
    for (char c : name) rig.Press(c == ' ' ? pixie::Key::Space : static_cast<pixie::Key>('A' + c - 'a'));
}
void ChooseSave(Rig& rig, int choice) { rig.Click(Middle(Sandbox::ChipSaveButtonRect(choice, {1280, 720}))); }
pixie::Entity Find(Rig& rig, pixie::Entity chip, PieceKind kind) {
    for (const auto e : ContentsOf(rig.world, chip)) if (e.Has<Piece>() && e.Get<Piece>().kind == kind) return e;
    return {};
}
}

TEST(ChipAuthoringBuildBoxEditPinsAndSaveThroughRealGestures) {
    Rig rig;
    const auto input = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    CreateWire(rig.world, input, gate, 0, {});
    CreateWire(rig.world, gate, output, 0, {});
    rig.Run(2);
    Button(rig, Action::Build);
    CHECK(rig.Game().BuildingChip());
    rig.DragTo(rig.Screen({-260, -100}), rig.Screen({260, 100}));
    const auto chip = EditingChip(rig.world);
    CHECK(chip && rig.Game().Viewing() && !rig.Game().BuildingChip());
    if (!chip) return;
    CHECK(chip.Get<Piece>().inputs == 1 && chip.Get<Piece>().outputs == 1);
    const auto before = gate.Get<Inside>().position;
    const auto at = gate.Get<pixie::Transform2D>().position;
    rig.DragTo(rig.Screen(at), rig.Screen(at + pxVec2(32, 16)));
    CHECK(gate.Get<Inside>().position != before);
    CHECK(input.Get<Inside>().chip == chip.Id() && output.Get<Inside>().chip == chip.Id());
    const auto inputAt = input.Get<pixie::Transform2D>().position;
    const auto half = BoxHalfSize(chip.Get<Piece>());
    const double scale = chip.Get<Chip>().contentScale;
    rig.DragTo(rig.Screen(inputAt), rig.Screen({-60.0, -half.y / scale}));
    CHECK(chip.Get<Piece>().inputPositions.size() == 1);
    CHECK(chip.Get<Piece>().inputPositions[0].y == -1.0);
    const auto moved = gate.Get<Inside>().position;
    // Placing/deleting a gate belongs to the current chip and does not create top-level pieces.
    const auto extra = rig.Place(PieceKind::And, {96, 48});
    CHECK(extra && extra.Has<Inside>() && extra.Get<Inside>().chip == chip.Id());
    rig.Press(pixie::Key::Delete);
    CHECK(!extra.IsAlive());
    Button(rig, Action::Build);
    ChooseSave(rig, 1);
    Type(rig, "created chip");
    rig.Press(pixie::Key::Enter);
    CHECK(!rig.Game().Viewing() && chip.Get<Chip>().locked);
    CHECK(chip.Get<Chip>().name == "created chip");
    const auto file = std::filesystem::path(chip.Get<Chip>().documentPath);
    CHECK(std::filesystem::is_regular_file(file));
    if (!std::filesystem::is_regular_file(file)) return;
    const auto bytes = Read(file);
    const auto package = nlohmann::json::parse(bytes);
    CHECK(package["circuits"].size() == 1);
    CHECK(package["meta"]["chipDocument"] == true);
    bool listed = false;
    for (const auto& save : ListSaves(SavesFolder("LogicSandbox"))) listed = listed || (save.path == file && save.chipDocument);
    CHECK(listed);
    const auto placed = PlaceTemplate(rig.world, rig.types, file, {600, 0});
    CHECK(placed.size() == 1);
    if (placed.empty()) return;
    const auto copy = placed.front();
    CHECK(copy.Get<Chip>().locked && copy.Get<Piece>().inputPositions == chip.Get<Piece>().inputPositions);
    CHECK(Find(rig, copy, PieceKind::Not).Get<Inside>().position == moved);
    // Unlock the first instance with its visible lock; editing it does not affect its copy.
    rig.Game().SelectOnly(std::vector<pixie::Entity>{chip});
    const auto lock = Sandbox::LockOf(chip, rig.camera);
    CHECK(lock.has_value());
    if (!lock) return;
    rig.Click(rig.camera.WorldToScreen(lock->at));
    CHECK(EditingChip(rig.world).Id() == chip.Id());
    const auto position = gate.Get<pixie::Transform2D>().position;
    rig.DragTo(rig.Screen(position), rig.Screen(position + pxVec2(16, 0)));
    CHECK(Find(rig, copy, PieceKind::Not).Get<Inside>().position == moved);
    CHECK(Read(file) == bytes);
    Button(rig, Action::Save);
    ChooseSave(rig, 0);
    CHECK(!rig.Game().Viewing() && chip.Get<Chip>().locked);
    CHECK(Read(file) != bytes);
    // No implicit replacement through save-as.
    const auto afterOverwrite = Read(file);
    CHECK(!SaveChipDocument(rig.world, rig.types, chip, "created chip", file, false).ok);
    CHECK(Read(file) == afterOverwrite);
}

TEST(ChipAuthoringPortableDefinitionsDeduplicateAndPreserveNestedStateIsolation) {
    const auto sourceFolder = SavesFolder("LogicSandbox").parent_path() / "authoring-source";
    CHECK(InitializeStarterLibrary(sourceFolder).ok);
    const auto halfFile = LibraryFile(sourceFolder, "half adder");
    const auto originalHalf = Read(halfFile);
    Rig rig;
    const auto placed = PlaceTemplate(rig.world, rig.types, LibraryFile(sourceFolder, "full adder"), {0, 0});
    CHECK(placed.size() == 1);
    if (placed.empty()) return;
    const auto root = placed.front();
    const auto file = sourceFolder.parent_path() / "portable" / "full chip.json";
    CHECK(SaveChipDocument(rig.world, rig.types, root, "full chip", file, false).ok);
    auto package = nlohmann::json::parse(Read(file));
    CHECK(package["circuits"].size() == 2);
    CHECK(Read(halfFile) == originalHalf);
    Rig deduplicated;
    const auto shared = PlaceTemplate(deduplicated.world, deduplicated.types, file, {0, 0});
    CHECK(shared.size() == 1);
    if (shared.empty()) return;
    std::vector<pixie::Entity> sharedHalves;
    for (const auto e : ContentsOf(deduplicated.world, shared[0])) if (e.Has<Chip>()) sharedHalves.push_back(e);
    CHECK(sharedHalves.size() == 2);
    if (sharedHalves.size() != 2) return;
    const auto firstGate = Find(deduplicated, sharedHalves[0], PieceKind::Xor);
    const auto secondGate = Find(deduplicated, sharedHalves[1], PieceKind::Xor);
    CHECK(firstGate && secondGate && firstGate.Id() != secondGate.Id());
    firstGate.Get<Piece>().kind = PieceKind::Xnor;
    CHECK(secondGate.Get<Piece>().kind == PieceKind::Xor);
    // A modified nested instance gets its own complete definition despite sharing its old name.
    std::vector<pixie::Entity> halves;
    for (const auto e : ContentsOf(rig.world, root)) if (e.Has<Chip>()) halves.push_back(e);
    CHECK(halves.size() == 2);
    if (halves.size() != 2) return;
    const auto changed = Find(rig, halves[0], PieceKind::Xor);
    CHECK(changed.IsAlive());
    if (!changed) return;
    changed.Get<Piece>().kind = PieceKind::Xnor;
    MarkPieceDirty(changed);
    CHECK(SaveChipDocument(rig.world, rig.types, root, "full chip", file, true).ok);
    package = nlohmann::json::parse(Read(file));
    CHECK(package["circuits"].size() == 3);
    // Only the portable file is needed to load the complete nested circuit.
    const auto isolated = sourceFolder.parent_path() / "isolated portable";
    std::filesystem::create_directories(isolated);
    const auto standalone = isolated / "full chip.json";
    std::filesystem::copy_file(file, standalone, std::filesystem::copy_options::overwrite_existing);
    Rig loaded;
    const auto clones = PlaceTemplate(loaded.world, loaded.types, standalone, {0, 0});
    CHECK(clones.size() == 1);
    if (clones.empty()) return;
    int xnor = 0, xorCount = 0;
    for (const auto e : ContentsOf(loaded.world, clones[0])) if (e.Has<Piece>()) {
        xnor += e.Get<Piece>().kind == PieceKind::Xnor;
        xorCount += e.Get<Piece>().kind == PieceKind::Xor;
    }
    CHECK(xnor == 1 && xorCount == 1);
    std::vector<pixie::Entity> originalInputs, loadedInputs;
    for (std::size_t pin = 0; pin < 3; ++pin) {
        originalInputs.push_back(CreatePiece(rig.world, PieceKind::In, {-1000.0, pin * 96.0}));
        loadedInputs.push_back(CreatePiece(loaded.world, PieceKind::In, {-1000.0, pin * 96.0}));
        CreateWire(rig.world, originalInputs.back(), root, static_cast<int>(pin), {});
        CreateWire(loaded.world, loadedInputs.back(), clones[0], static_cast<int>(pin), {});
    }
    for (int value = 0; value < 8; ++value) {
        for (std::size_t pin = 0; pin < 3; ++pin) for (const auto e : {originalInputs[pin], loadedInputs[pin]}) {
            e.Get<Piece>().on = (value & (1 << pin)) != 0;
            MarkPieceDirty(e);
        }
        rig.Run(180); loaded.Run(180);
        CHECK(OutputOf(root, 0) == OutputOf(clones[0], 0));
        CHECK(OutputOf(root, 1) == OutputOf(clones[0], 1));
    }
    CHECK(Read(halfFile) == originalHalf);
}

TEST(ChipAuthoringRejectsAnIncompleteBoxAndCancellationDoesNotChangeTheCircuit) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    CreateWire(rig.world, source, gate, 0, {});
    CreateWire(rig.world, gate, output, 0, {});
    Button(rig, Action::Build);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().BuildingChip() && !source.Has<Inside>());
    Button(rig, Action::Build);
    rig.DragTo(rig.Screen({-240, -100}), rig.Screen({80, 100}));
    CHECK(!EditingChip(rig.world) && !source.Has<Inside>() && !gate.Has<Inside>());
    CHECK(rig.WireCount() == 2);
    CHECK(rig.Game().Message().find("complete circuit") != std::string::npos);
}

TEST(ChipAuthoringBuildPreservesExternalConnectionsThroughBoundaryPorts) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::In, {-400, 0});
    const auto input = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {400, 0});
    const auto before = CreateWire(rig.world, source, input, 0, {});
    CreateWire(rig.world, input, gate, 0, {});
    CreateWire(rig.world, gate, output, 0, {});
    const auto after = CreateWire(rig.world, output, lamp, 0, {});
    Button(rig, Action::Build);
    rig.DragTo(rig.Screen({-260, -100}), rig.Screen({260, 100}));
    const auto chip = EditingChip(rig.world);
    CHECK(chip);
    if (!chip) return;
    CHECK(before.Get<Wire>().to == chip.Id() && after.Get<Wire>().from == chip.Id());
    CHECK(!source.Has<Inside>() && !lamp.Has<Inside>());
    rig.Run(180);
    CHECK(rig.Lit(lamp));
    source.Get<Piece>().on = true;
    MarkPieceDirty(source);
    rig.Run(180);
    CHECK(!rig.Lit(lamp));
}

TEST(ChipAuthoringNestedResizeAndEditingStayWithinTheSelectedInstance) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "nested-authoring-source";
    CHECK(InitializeStarterLibrary(folder).ok);
    const auto source = LibraryFile(folder, "full adder");
    const auto original = Read(source);
    Rig rig;
    const auto placed = PlaceTemplate(rig.world, rig.types, source, {0, 0});
    CHECK(placed.size() == 1);
    if (placed.empty()) return;
    const auto parent = placed[0];
    rig.Game().SelectOnly(placed);
    const auto parentLock = Sandbox::LockOf(parent, rig.camera);
    CHECK(parentLock.has_value());
    if (!parentLock) return;
    rig.Click(rig.Screen(parentLock->at));
    CHECK(EditingChip(rig.world).Id() == parent.Id());
    std::vector<pixie::Entity> halves;
    for (const auto e : ContentsOf(rig.world, parent)) if (e.Has<Chip>()) halves.push_back(e);
    CHECK(halves.size() == 2);
    if (halves.size() != 2) return;
    const auto child = halves[0], sibling = halves[1];
    const double before = child.Get<Piece>().width, siblingBefore = sibling.Get<Piece>().width;
    rig.Game().SelectOnly(std::vector<pixie::Entity>{child});
    const auto handle = Sandbox::ResizeHandle(child, rig.camera);
    CHECK(handle.has_value());
    if (!handle) return;
    rig.DragTo(rig.Screen(*handle), rig.Screen(*handle + pxVec2(96, 48)));
    CHECK(child.Get<Piece>().width > before && sibling.Get<Piece>().width == siblingBefore);
    const auto childLock = Sandbox::LockOf(child, rig.camera);
    CHECK(childLock.has_value());
    if (!childLock) return;
    rig.Click(rig.Screen(childLock->at));
    CHECK(EditingChip(rig.world).Id() == child.Id());
    const auto added = rig.Place(PieceKind::And, {0, 80});
    CHECK(added && added.Get<Inside>().chip == child.Id());
    rig.Press(pixie::Key::Delete);
    Button(rig, Action::Build); ChooseSave(rig, 1);
    while (!rig.Game().TypedName().empty()) rig.Press(pixie::Key::Backspace);
    Type(rig, "inner changed"); rig.Press(pixie::Key::Enter);
    CHECK(EditingChip(rig.world).Id() == parent.Id());
    CHECK(child.Get<Chip>().locked && !parent.Get<Chip>().locked && sibling.Get<Chip>().locked);
    CHECK(Read(source) == original);
}

TEST(ChipAuthoringPinCoordinatesAndHeightInvalidateCachedWireRoutes) {
    Rig rig;
    const auto input = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    const auto internal = CreateWire(rig.world, input, output, 0, {});
    const auto root = MakeChip(rig.world, std::vector<pixie::Entity>{input, output, internal}, "ports", {0, 0});
    const auto source = CreatePiece(rig.world, PieceKind::In, {-600, 0});
    const auto wire = CreateWire(rig.world, source, root, 0, {});
    RouteAllWires(rig.world, false, false);
    root.Get<Piece>().inputPositions = {{0, -1}};
    RouteAllWires(rig.world, false, false);
    const auto first = wire.Get<pixie::Path>().points.back();
    CHECK(first == GeometryOf(root)->inputs[0].end);
    root.Get<Piece>().height = 360.0;
    RouteAllWires(rig.world, false, false);
    CHECK(wire.Get<pixie::Path>().points.back() == GeometryOf(root)->inputs[0].end);
    CHECK(wire.Get<pixie::Path>().points.back() != first);
}

TEST(ChipAuthoringEachWallResizesIndependentlyAndRoundTripsWithoutMovingContent) {
    Rig rig;
    const auto input = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    CreateWire(rig.world, input, gate, 0, {});
    CreateWire(rig.world, gate, output, 0, {});
    Button(rig, Action::Build);
    rig.DragTo(rig.Screen({-260, -100}), rig.Screen({260, 100}));
    const auto chip = EditingChip(rig.world);
    CHECK(chip);
    if (!chip) return;
    const double scale = chip.Get<Chip>().contentScale;
    const auto authored = gate.Get<Inside>().position;
    const auto physical = Compose(ContentTransform(chip), LocalTransform(gate.Get<Inside>())).position;
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-7; };
    for (int side = 0; side < 4; ++side) {
        const auto b = ChipEditorBounds(chip);
        // Avoid the ports and the toolbar; resizing works along the entire free edge.
        const pxPoint at = side == 0 ? pxPoint(b.x + b.width * 0.7, b.y)
            : side == 1 ? pxPoint(b.x + b.width, b.y + b.height * 0.75)
            : side == 2 ? pxPoint(b.x + b.width * 0.7, b.y + b.height)
            : pxPoint(b.x, b.y + b.height * 0.75);
        const pxVec2 delta = side == 0 ? pxVec2(0, -32) : side == 1 ? pxVec2(32, 0)
            : side == 2 ? pxVec2(0, 32) : pxVec2(-32, 0);
        rig.DragTo(rig.Screen(at), rig.Screen(at + delta));
        const auto after = ChipEditorBounds(chip);
        CHECK(near(after.x, b.x + (side == 3 ? -32.0 : 0.0)));
        CHECK(near(after.y, b.y + (side == 0 ? -32.0 : 0.0)));
        CHECK(near(after.width, b.width + (side == 1 || side == 3 ? 32.0 : 0.0)));
        CHECK(near(after.height, b.height + (side == 0 || side == 2 ? 32.0 : 0.0)));
        CHECK(gate.Get<Inside>().position == authored);
        CHECK(gate.Get<pixie::Transform2D>().position == authored);
        CHECK(chip.Get<Chip>().contentScale == scale);
        const auto outside = Compose(ContentTransform(chip), LocalTransform(gate.Get<Inside>())).position;
        CHECK(near(outside.x, physical.x) && near(outside.y, physical.y));
        CHECK(near(input.Get<pixie::Transform2D>().position.y, 0.0));
    }
    // A corner moves its two adjacent walls and preserves the opposite corner.
    auto b = ChipEditorBounds(chip);
    rig.DragTo(rig.Screen({b.x + b.width, b.y + b.height}), rig.Screen({b.x + b.width + 24, b.y + b.height + 40}));
    auto after = ChipEditorBounds(chip);
    CHECK(near(after.x, b.x) && near(after.y, b.y));
    CHECK(near(after.width, b.width + 24) && near(after.height, b.height + 40));
    // Ports remain draggable after the authored center has moved.
    rig.DragTo(rig.Screen(input.Get<pixie::Transform2D>().position), rig.Screen({after.x + after.width * 0.6, after.y}));
    CHECK(chip.Get<Piece>().inputPositions[0].y == -1.0);
    CHECK(near(GeometryOf(input)->body[0].y, after.y) || near(GeometryOf(input)->body[1].y, after.y));
    const auto center = chip.Get<Chip>().contentCenter;
    CHECK(center != pxPoint(0, 0));
    Button(rig, Action::Build); ChooseSave(rig, 1); Type(rig, "independent walls"); rig.Press(pixie::Key::Enter);
    const auto copies = PlaceTemplate(rig.world, rig.types, chip.Get<Chip>().documentPath, {700, 0});
    CHECK(copies.size() == 1);
    if (copies.empty()) return;
    CHECK(copies[0].Get<Chip>().contentCenter == center);
    CHECK(copies[0].Get<Chip>().contentScale == scale);
    CHECK(copies[0].Get<Piece>().width == chip.Get<Piece>().width);
    CHECK(copies[0].Get<Piece>().height == chip.Get<Piece>().height);
    CHECK(Find(rig, copies[0], PieceKind::Not).Get<Inside>().position == authored);
}

TEST(ChipAuthoringAsymmetricNestedBoundsPreservePlacementAndPortableLayout) {
    Rig rig;
    const auto input = CreatePiece(rig.world, PieceKind::In, {-160, 0});
    const auto gate = CreatePiece(rig.world, PieceKind::Not, {0, 0});
    const auto output = CreatePiece(rig.world, PieceKind::Out, {160, 0});
    const auto a = CreateWire(rig.world, input, gate, 0, {}), b = CreateWire(rig.world, gate, output, 0, {});
    const auto child = MakeChip(rig.world, std::vector{input, gate, output, a, b}, "child", {0, 0});
    const auto parent = MakeChip(rig.world, std::vector{child}, "parent", {100, 60});
    auto& local = child.Get<Inside>();
    local.rotation = 0.4; local.scale = {-1.2, 1.2};
    parent.Get<Chip>().locked = false;
    rig.Game().Enter(rig.world, rig.camera, parent);
    PlaceContents(rig.world, nullptr);
    const auto before = gate.Get<pixie::Transform2D>().position;
    child.Get<Chip>().locked = false;
    rig.Game().Enter(rig.world, rig.camera, child);
    const auto bounds = ChipEditorBounds(child);
    ResizeChipBounds(rig.world, child, {bounds.x - 64, bounds.y - 40, bounds.width + 64, bounds.height + 40});
    PlaceContents(rig.world, nullptr);
    rig.Game().Leave(rig.world, 1);
    PlaceContents(rig.world, nullptr);
    const auto after = gate.Get<pixie::Transform2D>().position;
    CHECK(std::abs(before.x - after.x) < 1e-7 && std::abs(before.y - after.y) < 1e-7);
    const auto file = SavesFolder("LogicSandbox") / "bundles" / "nested-asymmetric.json";
    CHECK(SaveChipDocument(rig.world, rig.types, parent, "nested asymmetric", file, false).ok);
    const auto loaded = PlaceTemplate(rig.world, rig.types, file, {600, 0});
    CHECK(loaded.size() == 1);
    if (loaded.empty()) return;
    const auto copy = Find(rig, loaded[0], PieceKind::Chip);
    CHECK(copy && copy.Get<Chip>().contentCenter == child.Get<Chip>().contentCenter);
    if (!copy) return;
    CHECK(copy.Get<Piece>().width == child.Get<Piece>().width);
    CHECK(copy.Get<Inside>().position == child.Get<Inside>().position);
    CHECK(copy.Get<Inside>().rotation == child.Get<Inside>().rotation);
}
