#include "LogicSandboxProject.hpp"

#include "Chips.hpp"
#include "CircuitBoard.hpp"
#include "CircuitWorld.hpp"
#include "Cpu8Rom.hpp"
#include "LessonPanel.hpp"
#include "Library.hpp"
#include "Pieces.hpp"
#include "Practice.hpp"
#include "Saves.hpp"
#include "Signals.hpp"
#include "Telemetry.hpp"
#include "Wires.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/PlayerExit.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/Shape.hpp"
#include "pixie/runtime/Sprite.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"
#include "pixie/runtime/UserData.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <optional>

LogicSandboxProject::LogicSandboxProject() {
    sandbox_.beforeEdit = [this](pixie::World& world) { history_.Begin(world); };
    pixie::DescribeRuntimeComponents(types_);
    Describe(types_);
}

void LogicSandboxProject::Describe(pixie::ComponentTypes& types) const {
    DescribeCircuitComponents(types);
}

void LogicSandboxProject::PrepareCircuit(pixie::World& world) {
    PrepareCircuitWorld(world);
    sandbox_.Reset();
    programEditor_.Close();
    if (cpu8::HasBoard(world)) {
        sandbox_.SetLesson(FindExample(cpu8::Example));
        sandbox_.GetPanel().SetSignalSpeed(Panel::kMaxSpeed);
    }
    if (sandbox_.CurrentPage() == Page::Templates) RefreshTemplates();
}

void LogicSandboxProject::RefreshTemplates() {
    auto templates = ListTemplates(TemplatesFolder(Name()));
    for (const auto& save : ListSaves(SavesFolder(Name()))) {
        if (save.whole) continue;
        const auto found = std::find_if(templates.begin(), templates.end(), [&](const TemplateInfo& item) { return item.name == save.name; });
        const TemplateInfo item{save.path, save.name, save.inputs, save.outputs, save.pieces, save.wires};
        if (found == templates.end()) templates.push_back(item);
        else if (save.chipDocument) *found = item;
    }
    std::sort(templates.begin(), templates.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    sandbox_.SetTemplates(templates);
}

void LogicSandboxProject::ReopenLast(pixie::World& world, pixie::Camera2D& camera) {
    const std::filesystem::path saves = SavesFolder(Name());
    const std::optional<std::string> name = LastSaved(saves);
    if (!name) {
        return;
    }
    // The library's circuit rather than its bundle, when there are both.
    std::optional<SaveInfo> found;
    for (const SaveInfo& save : ListSaves(saves)) {
        if (save.name == *name && (!found || found->bundle)) {
            found = save;
        }
    }
    if (!found) {
        return;
    }
    std::vector<pixie::Entity> added;
    const SaveReport report = LoadFromLibrary(world, types_, *found, pxPoint(0.0, 0.0), added);
    if (!report.ok) {
        return;
    }
    PrepareCircuit(world);
    // Framed: the whole circuit in the view.
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    bool any = false;
    world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity piece, const Piece&, const pixie::Transform2D&) {
        const std::optional<PieceGeometry> geometry = piece.Has<Inside>() ? std::nullopt : GeometryOf(piece);
        if (!geometry) {
            return;
        }
        for (const pxPoint corner : geometry->body) {
            left = any ? std::min(left, corner.x) : corner.x;
            right = any ? std::max(right, corner.x) : corner.x;
            top = any ? std::min(top, corner.y) : corner.y;
            bottom = any ? std::max(bottom, corner.y) : corner.y;
            any = true;
        }
    });
    if (any) {
        camera.SetCenter(pxPoint((left + right) * 0.5, (top + bottom) * 0.5));
        const pixie::FramebufferSize view = camera.Viewport();
        if (view.width > 0 && view.height > 0 && right > left && bottom > top) {
            camera.SetZoom(0.9 * std::min(view.width / (right - left), view.height / (bottom - top)));
        }
    }
    sandbox_.Say(world, std::format("Reopened \"{}\", the circuit last loaded or saved.", *name));
}

void LogicSandboxProject::Build(pixie::World& world, pixie::Camera2D& camera) {
    history_.Clear();
    pendingImport_.reset();
    startMenu_ = menusEnabled_; pauseMenu_ = false; quitRequested_ = false;
    if (menusEnabled_) {
        sandbox_.GetPanel().SetSignalSpeed(kSignalSpeed);
        if (!sandbox_.GetPanel().Paused()) sandbox_.GetPanel().TogglePause();
    }
    world.GetTelemetry().SetEnabled(true); // The native host can override collection independently.
    // The scene's pieces and wires are in the World already.
    pixie::SceneProject::Build(world, camera);
    PrepareCircuit(world);
    reopenPending_ = reopenLast_;
    libraryPending_ = initializeLibrary_;
    world.AddSystem(pixie::SystemPhase::PostUpdate, "signals",
                    [this](pixie::World& w, const pixie::FrameTime& time, const pixie::Input&) {
                        // The slider is a time scale: the circuit's own time runs speed / kSignalSpeed times
                        // as fast as the frames', in steps of a frame's length, so a circuit does the same
                        // at every speed, only slower or faster. Paused, it waits, but for a step asked for.
                        Panel& panel = sandbox_.GetPanel();
                        if (MenuVisible() || programEditor_.IsOpen()) return;
                        if (sandbox_.cpuRunning && !panel.Paused() && !sandbox_.Catalog().IsOpen() &&
                            !sandbox_.IsLoadMenuOpen() && !sandbox_.IsNaming() && !sandbox_.Viewing()) {
                            sandbox_.cpuRunning = cpu8::Clock(w, true);
                        }
                        int steps = 0;
                        if (panel.Paused()) {
                            steps = panel.TakeStep() ? 1 : 0;
                        } else {
                            circuitTime_ += time.delta * panel.SignalSpeed() / kSignalSpeed;
                            steps = static_cast<int>(std::floor(circuitTime_ / time.delta + 1e-6));
                            circuitTime_ -= steps * time.delta;
                        }
                        // LampLit repeats the same message at the same World time within this batch.
                        auto& telemetry = TelemetryOf(w);
                        telemetry.lastBatchSteps = steps;
                        telemetry.steps += steps;
                        w.GetTelemetry().Increment(telemetry.stepMetric,static_cast<std::uint64_t>(steps));
                        telemetry.simulatedSeconds += steps * time.delta;
                        SignalEvents events;
                        {
                            pixie::TelemetryScope measure(w.GetTelemetry(),telemetry.simulationMetric);
                            events = StepSignals(w, time.delta, steps);
                        }
                        if (events.lampsLit > 0) {
                            sandbox_.LampLit(w);
                        }
                        PresentSignals(w, circuitTime_);
                    });
}

bool LogicSandboxProject::HandleProgram(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input) {
    const auto v = camera.Viewport();
    const pxVec2 size(v.width, v.height);
    auto& panel = sandbox_.GetPanel();
    if (programEditor_.IsOpen()) {
        if (programEditor_.Update(input, size)) {
            history_.Begin(world);
            const bool loaded = cpu8::ReplaceRom(world, programEditor_.Program(), programEditor_.Source());
            history_.Commit(world);
            if (!loaded) {
                programEditor_.Error("Check ROM pins and lock the ROM before loading.");
                return true;
            }
            programEditor_.Close();
            sandbox_.SelectOnly({});
            if (panel.Paused()) panel.TogglePause();
            sandbox_.Say(world, "Program loaded. CLK advances one cycle. Run stops at HALT.");
        }
        return true;
    }
    if (!sandbox_.Lesson() || !sandbox_.Lesson()->Cpu8() || sandbox_.Viewing() || sandbox_.IsNaming() ||
        sandbox_.Catalog().IsOpen() || sandbox_.GetPieceMenu().IsOpen() || sandbox_.IsLoadMenuOpen() ||
        panel.Focus() || input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl)) return false;
    const auto click = [&](int i) { return sandbox_.ShowingLesson() && input.WasPressed(pixie::MouseButton::Left) &&
        Cpu8Button(size, i).width > 0 && Cpu8Button(size, i).Contains(input.Cursor()); };
    if (input.WasPressed(pixie::Key::P) || click(0)) {
        sandbox_.cpuRunning = false;
        const auto rom = cpu8::FindRom(world);
        if (!rom || !cpu8::HasBoard(world)) sandbox_.Say(world, "Open a board with one program ROM and one CPU.");
        else programEditor_.Open(rom.Get<Chip>().assembly);
        return true;
    }
    const bool run = input.WasPressed(pixie::Key::F5) || click(1);
    const bool clock = input.WasPressed(pixie::Key::F6) || click(2);
    if (!run && !clock) return false;
    if (panel.Paused()) panel.TogglePause();
    sandbox_.cpuRunning = run && !sandbox_.cpuRunning;
    if (clock && !cpu8::Clock(world, false))
        sandbox_.Say(world, "Wait for the signals to settle before pressing CLK.");
    return true;
}

void LogicSandboxProject::BeforeStep(pixie::World& world, pixie::Camera2D& camera, const pixie::Input& input) {
    menuCursor_ = input.Cursor();
    if (!MenuVisible() && !pendingImport_ && HandleProgram(world,camera,input)) return;
    if (pendingImport_) {
        // Present one frame before constructing the large bundle on the world's owning thread.
        // A host that steps without rendering can still finish the import.
        if (input.WasPressed(pixie::Key::Escape)) {
            pendingImport_.reset();
        } else if (--loadingFrames_ <= 0) {
            Run(world, *pendingImport_, camera);
            pendingImport_.reset();
            history_.Commit(world);
        }
        return;
    }
    if (menusEnabled_) {
        if (MenuVisible()) {
            const pxVec2 size(camera.Viewport().width, camera.Viewport().height);
            const bool click = input.WasPressed(pixie::MouseButton::Left);
            if (click && MenuButtonRect(size, 1).Contains(menuCursor_)) {
                quitRequested_ = true;
                pixie::RequestPlayerExit(world);
                return;
            }
            const bool catalog = input.WasPressed(pixie::Key::C) || (click && MenuButtonRect(size, 3).Contains(menuCursor_));
            if (startMenu_ && ((click && MenuButtonRect(size, 2).Contains(menuCursor_)) || catalog)) {
                startMenu_ = false;
                sandbox_.OpenCatalog(catalog ? CatalogPage::Basic : CatalogPage::Examples);
                return;
            }
            if ((click && MenuButtonRect(size, 0).Contains(menuCursor_)) || input.WasPressed(pixie::Key::Enter) ||
                (pauseMenu_ && input.WasPressed(pixie::Key::Escape))) {
                if (pauseMenu_ && sandbox_.GetPanel().Paused() != pausedBeforeMenu_) sandbox_.GetPanel().TogglePause();
                startMenu_ = pauseMenu_ = false;
            }
            return; // The activating click never reaches the circuit underneath.
        }
        if (input.WasPressed(pixie::Key::Escape) && !sandbox_.UsesEscape() && !sandbox_.GetPanel().Focus()) {
            pausedBeforeMenu_ = sandbox_.GetPanel().Paused();
            if (!pausedBeforeMenu_) sandbox_.GetPanel().TogglePause();
            pauseMenu_ = true;
            return;
        }
    }
    auto& telemetry = TelemetryOf(world);
    if (!sandbox_.Catalog().IsOpen() && input.WasPressed(pixie::Key::F4)) {
        telemetry.visible = !telemetry.visible;
        telemetry.frameWindow = {}; telemetry.frames = 0;
    }
    pixie::TelemetryScope measure(world.GetTelemetry(),telemetry.updateMetric);
    RefreshTelemetry(world);
    if (sandbox_.Viewing()) PlaceContents(world, &camera);
    if (libraryPending_) {
        libraryPending_ = false;
        const auto report = InitializeStarterLibrary(SavesFolder(Name()));
        if (!menusEnabled_ || sandbox_.CurrentPage() == Page::Templates) RefreshTemplates();
        if (!report.ok) sandbox_.Say(world, report.message);
    }
    // Reopening the last save is an explicit option for tools and tests.
    if (reopenPending_) {
        reopenPending_ = false;
        ReopenLast(world, camera);
    }
    // Catalog input owns the wheel, typing and shortcuts, including at the maximum chip zoom.
    if (sandbox_.Catalog().IsOpen()) {
        sandbox_.Update(world, camera, input);
        if (const auto command = sandbox_.TakeCommand()) {
            if (menusEnabled_ && command->example && command->example->Bundle()) {
                pendingImport_ = command;
                loadingFrames_ = 6;
            } else Run(world, *command, camera);
        }
        if (!input.IsDown(pixie::MouseButton::Left)) history_.Commit(world);
        return;
    }
    // The middle button pans and the wheel zooms, as in every view.
    if (input.Scroll().y > 0 && camera.Zoom() >= pixie::Camera2D::kMaxZoom * 0.999 &&
        !sandbox_.IsLoadMenuOpen() && !sandbox_.GetPieceMenu().IsOpen()) {
        if (const auto chip = Sandbox::ChipAt(world, camera, input.Cursor())) {
            sandbox_.Enter(world, camera, chip);
            sandbox_.Say(world, "Zoom limit: focused inside the chip at full size. Esc returns.");
        }
    }
    const bool control = input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl);
    if (control && !sandbox_.IsNaming() && !input.IsDown(pixie::MouseButton::Left) &&
        (input.WasPressed(pixie::Key::Z) || input.WasPressed(pixie::Key::U) || input.WasPressed(pixie::Key::Y))) {
        const bool redo = !input.WasPressed(pixie::Key::Z) || input.IsDown(pixie::Key::LeftShift) || input.IsDown(pixie::Key::RightShift);
        const bool changed = redo ? history_.Redo(world) : history_.Undo(world);
        if (changed) {
            sandbox_.AfterHistory(world);
            if (cpu8::HasBoard(world)) {
                sandbox_.SetLesson(FindExample(cpu8::Example));
                cpu8::Reset(world);
            }
        }
        sandbox_.Say(world, changed ? (redo ? "Redone." : "Undone.") : "No edit in that direction.");
        return;
    }
    if (!sandbox_.IsLoadMenuOpen() && !sandbox_.GetPieceMenu().IsOpen()) pixie::SceneProject::BeforeStep(world, camera, input);
    // A new press on the read-only telemetry surface cannot place or delete a circuit item.
    // Held drags still reach their existing owner when crossing the overlay.
    const auto view = camera.Viewport();
    const bool telemetryPress = telemetry.visible && TelemetryRect({static_cast<double>(view.width), static_cast<double>(view.height)}).Contains(input.Cursor()) &&
        (input.WasPressed(pixie::MouseButton::Left) || input.WasPressed(pixie::MouseButton::Right));
    if (!telemetryPress) sandbox_.Update(world, camera, input);
    if (sandbox_.TakeTemplatesWanted()) {
        RefreshTemplates();
    }
    if (sandbox_.TakeSavesWanted()) {
        sandbox_.SetSaves(ListSaves(SavesFolder(Name())));
    }
    if (const std::optional<Command> command = sandbox_.TakeCommand()) {
        Run(world, *command, camera);
    }
    // A piece turned inside a chip turns in its template too.
    for (const Sandbox::Turned& turned : sandbox_.TakeTurned()) {
        auto folder = TemplatesFolder(Name());
        if (const auto* inside = turned.piece.TryGet<Inside>()) {
            const auto chip = world.Wrap(inside->chip);
            if (chip.Has<Chip>()) {
                const auto file = LibraryFile(SavesFolder(Name()), chip.Get<Chip>().name);
                if (!std::filesystem::exists(folder / (chip.Get<Chip>().name + ".json")) && !file.empty()) folder = file.parent_path();
            }
        }
        const SaveReport report = TurnInTemplate(world, turned.piece, turned.turn, folder);
        sandbox_.Say(world, report.message);
    }
    // In or out of a chip: the view frames its content, or comes back to where it was.
    if (const std::optional<Framing> framing = sandbox_.TakeFraming()) {
        camera.SetCenter(framing->center);
        camera.SetZoom(framing->zoom);
    }
    if (!sandbox_.Viewing() && !sandbox_.IsLoadMenuOpen() && !sandbox_.GetPieceMenu().IsOpen()) {
        if (input.WasPressed(pixie::Key::Home) || input.WasPressed(pixie::Key::End)) {
            if (const auto board=TopCircuitBoard(world)) FrameCircuitBoard(world,camera,board,input.WasPressed(pixie::Key::Home));
            else FrameCircuitOverview(world,camera);
        }
    }
    if (!input.IsDown(pixie::MouseButton::Left)) history_.Commit(world);
}

void LogicSandboxProject::Run(pixie::World& world, const Command& command, pixie::Camera2D& camera) {
    if (command.action == Action::Build || command.action == Action::New || command.action == Action::Load ||
        command.action == Action::Place || command.action == Action::Paste) history_.Begin(world);
    switch (command.action) {
    case Action::RevealAll: break; // Handled locally by Sandbox.
    case Action::Delete:
        break;
    case Action::Build: {
        const auto pieces = sandbox_.Selection(world);
        if (const auto why = WhyNotTemplate(pieces); !why.empty()) { sandbox_.Say(world, why); break; }
        std::set<entt::entity> selected;
        for (const auto e : pieces) selected.insert(e.Id());
        std::vector<pixie::Entity> contents = pieces;
        std::vector<pixie::Entity> boundary;
        bool crossing = false;
        world.Each<const Wire>([&](pixie::Entity e, const Wire& wire) {
            const bool from = selected.contains(wire.from), to = selected.contains(wire.to);
            if (from != to) {
                const auto port = world.Wrap(from ? wire.from : wire.to);
                const bool valid = port.Has<Piece>() && (from ? IsOutputPort(port.Get<Piece>().kind) && wire.fromPin == 0
                    : IsInputPort(port.Get<Piece>().kind) && wire.toPin == 0);
                if (valid) boundary.push_back(e); else crossing = true;
            }
            if (from && to) contents.push_back(e);
        });
        if (crossing) { sandbox_.Say(world, "Include the complete circuit and its In/Out ports in the box; external wires must connect through those ports."); break; }
        const auto chip = MakeChip(world, contents, "New chip", command.at.value_or(pxPoint(0, 0)));
        chip.Get<Chip>().device = false;
        if (command.bounds) ResizeChip(world, chip, command.bounds->width, command.bounds->height);
        chip.Get<Chip>().locked = false;
        chip.Get<Chip>().revealed = true;
        for (const auto e : boundary) {
            auto& wire = e.Get<Wire>();
            if (selected.contains(wire.from)) { wire.fromPin = world.Wrap(wire.from).Get<Inside>().port; wire.from = chip.Id(); }
            if (selected.contains(wire.to)) { wire.toPin = world.Wrap(wire.to).Get<Inside>().port; wire.to = chip.Id(); }
        }
        MarkWiresChanged(world);
        RouteWiresOf(world, chip);
        sandbox_.Enter(world, camera, chip);
        PlaceContents(world, &camera);
        break;
    }
    case Action::SaveChip: {
        const auto chip = world.Wrap(command.chip);
        if (!chip.Has<Chip>()) break;
        const auto file = command.file.empty() ? SavesFolder(Name()) / "bundles" / (pixie::UserDataFolderName(command.name) + ".json") : command.file;
        const auto report = SaveChipDocument(world, types_, chip, command.name, file, command.overwrite);
        if (report.ok) {
            chip.Get<Chip>().name = command.name;
            chip.Get<Chip>().documentPath = file.string();
            chip.Get<Chip>().locked = true;
            chip.Get<Chip>().placed = false;
            if (sandbox_.Viewing()) sandbox_.Leave(world, sandbox_.ViewPath().size() - 1);
            sandbox_.SelectOnly(std::vector<pixie::Entity>{chip});
            RefreshTemplates();
            sandbox_.SetSaves(ListSaves(SavesFolder(Name())));
        }
        sandbox_.Say(world, report.message);
        break;
    }
    case Action::New:
        ClearCircuit(world);
        PrepareCircuit(world);
        camera.SetCenter({0, 0});
        camera.SetZoom(1);
        sandbox_.Say(world, "A new, empty circuit.");
        break;
    case Action::Save: {
        const SaveReport report = SaveToLibrary(world, types_, sandbox_.Selection(world), command.name, SavesFolder(Name()));
        if (report.ok) {
            RememberLast(SavesFolder(Name()), command.name);
        }
        sandbox_.Say(world, report.message);
        sandbox_.SetSaves(ListSaves(SavesFolder(Name())));
        break;
    }
    case Action::Load: {
        if (!command.save) {
            break;
        }
        if (command.save->chipDocument) {
            const auto placed = PlaceTemplate(world, types_, command.save->path, command.at.value_or(pxPoint(0, 0)));
            for (const auto e : placed) AttachToEditingChip(world, e);
            sandbox_.SelectOnly(placed);
            if (placed.size() == 1) FrameCircuitBoard(world, camera, placed.front());
            sandbox_.Say(world, placed.empty() ? "Could not load the chip document." : "Chip loaded.");
            break;
        }
        std::vector<pixie::Entity> added;
        const SaveReport report = command.example && command.example->practice
            ? OpenPractice(world, types_, *command.example, added)
            : LoadFromLibrary(world, types_, *command.save, command.at.value_or(pxPoint(0.0, 0.0)), added);
        if (report.ok) {
            if (!command.example) RememberLast(SavesFolder(Name()), command.save->name);
            PrepareCircuit(world);
            if (command.save->whole) FrameCircuitOverview(world,camera);
            const auto* example = command.example ? command.example : sandbox_.Lesson();
            if (example) {
                sandbox_.SetLesson(example);
                // Start the clocked examples in a known state through their actual clear input.
                // A quick press stays asserted until the circuit has settled, just like a click.
                for (const auto entity : added) {
                    const auto* piece = entity.TryGet<Piece>();
                    if (!piece || piece->kind != PieceKind::Button || (piece->label != "AC" && piece->label != "CLR")) continue;
                    if (!entity.Has<PieceState>()) entity.Add<PieceState>();
                    HoldButton(entity, true);
                    HoldButton(entity, false);
                }
                auto& panel = sandbox_.GetPanel();
                panel.SetShowWires(true);
                const auto speed = example->practice && !example->primitive ? 4 * kSignalSpeed : kSignalSpeed;
                panel.SetSignalSpeed(example->Bundle() || example->ProcessorLab() ? Panel::kMaxSpeed : speed);
                if (panel.Paused()) panel.TogglePause();
                break;
            }
            if (!command.save->whole) {
                sandbox_.SelectOnly(added);
            }
        }
        sandbox_.Say(world, report.message);
        break;
    }
    case Action::Template:
        sandbox_.Say(world, SaveTemplate(world, types_, sandbox_.Selection(world), command.name, TemplatesFolder(Name())).message);
        RefreshTemplates();
        break;
    case Action::Place: {
        const std::vector<pixie::Entity> placed = command.at ? PlaceTemplate(world, types_, command.file, *command.at) : std::vector<pixie::Entity>{};
        if (placed.empty()) {
            sandbox_.Say(world, std::format("Could not place \"{}\": its file cannot be read.", command.name));
            RefreshTemplates();
            break;
        }
        sandbox_.SelectOnly(placed);
        for (const auto entity : placed) AttachToEditingChip(world, entity);
        sandbox_.Say(world, std::format("Placed \"{}\".", command.name));
        break;
    }
    case Action::Copy: {
        const std::vector<pixie::Entity> pieces = sandbox_.Selection(world);
        if (pieces.empty()) {
            sandbox_.Say(world, "Select pieces to copy first.");
            break;
        }
        const Copy copy = CopyPieces(world, types_, pieces);
        sandbox_.SetClipboard(copy.text);
        pastes_ = 0;
        sandbox_.Say(world, std::format("Copied {} pieces and {} wires.", copy.pieces, copy.wires));
        break;
    }
    case Action::Paste: {
        if (sandbox_.Clipboard().empty()) {
            sandbox_.Say(world, "Nothing copied yet: Ctrl + C copies the selected pieces.");
            break;
        }
        // The button pastes beside the copy, further at each paste; Ctrl + V at the cursor.
        if (!command.at) {
            ++pastes_;
        }
        const double step = kPasteStep * pastes_;
        const std::vector<pixie::Entity> pasted = PasteCopy(world, types_, sandbox_.Clipboard(), command.at, pxVec2(step, step));
        for (const auto entity : pasted) AttachToEditingChip(world, entity);
        PlaceContents(world, nullptr);
        sandbox_.SelectOnly(pasted);
        sandbox_.Say(world, pasted.empty() ? "Could not paste the copy." : "Pasted.");
        break;
    }
    }
}

void LogicSandboxProject::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    if (MenuVisible()) return;
    auto& telemetry = TelemetryOf(world);
    pixie::TelemetryScope measure(world.GetTelemetry(),telemetry.overlayMetric);
    // A piece moved by a tool (the editor, in edit mode) takes its wires along. Wires whose ends a
    // tool removed are kept, so its undo brings the piece back wired. Chips carry their content, shown
    // when they are open on screen.
    RouteAllWires(world, false, false);
    const bool placed = PlaceContents(world, &camera);
    // Wires, and the pieces that only route them, hidden or shown; those in a chip are shown only
    // while it is open (PlaceContents). Done
    // again only when the checkbox changed, or while they are hidden, when a chip was placed again or
    // wires were made.
    const bool wires = sandbox_.GetPanel().ShowWires();
    const std::size_t count = world.Registry().storage<Wire>().size();
    if (wires != wiresShown_ || (!wires && (placed || count != wireCount_))) {
        world.Each<const Wire, pixie::Path>([&](pixie::Entity wire, const Wire&, pixie::Path& path) {
            path.visible = wires && OnView(wire);
        });
        // So do the pieces that only route them: splitters, relays, and buses' ends.
        world.Each<const Piece>([&](pixie::Entity piece, const Piece& p) {
            if (!RoutesOnly(p.kind)) {
                return;
            }
            const bool shown = wires && OnView(piece);
            if (auto* sprite = piece.TryGet<pixie::Sprite>()) {
                sprite->visible = shown;
            }
            if (auto* shape = piece.TryGet<pixie::Shape>()) {
                shape->visible = shown;
            }
        });
        wiresShown_ = wires;
    }
    wireCount_ = count;
    sandbox_.DrawOverlay(world, shapes, camera);
}

void LogicSandboxProject::DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) {
    if (MenuVisible()) { DrawMenu(screen); return; }
    if (pendingImport_) {
        const auto size = screen.Size();
        screen.FlushLayer();
        screen.Rect({0, 0}, size, {10, 14, 21, 244});
        const auto line = [&](std::string_view text, double y, double points, pxColorRgba color) {
            const pixie::TextStyle style{"assets/inter-regular.ttf", points, color};
            screen.Text(text, {(size.x - screen.MeasureText(text, style).x) * 0.5, size.y * 0.5 + y}, style);
        };
        const bool cpu = pendingImport_->example && pendingImport_->example->Cpu8();
        line(cpu ? "Opening the 8-bit CPU" : "Opening the modular calculator", -40, 22, {110, 221, 197});
        line(cpu ? "Connecting the program ROM, pipeline and interrupt controller."
                 : "Connecting 65,944 pieces and 98,018 wires. This can take a moment.", 4, 13, {181, 201, 218});
        loadingFrames_ = 1;
        return;
    }
    sandbox_.DrawScreen(world, screen);
    if (!sandbox_.Catalog().IsOpen()) DrawTelemetry(world, screen);
    if (programEditor_.IsOpen()) programEditor_.Draw(screen);
}

pxRect LogicSandboxProject::MenuButtonRect(pxVec2 size, int index) {
    const double width = std::min(320.0, std::max(120.0, size.x - 80.0));
    const int row = index == 2 ? 1 : index == 1 ? 2 : 0;
    const bool compact = size.y < 474;
    const double center = size.y * 0.5;
    if (index == 3) return {(size.x - width) * 0.5, center + (compact ? 104 : 166), width, 30};
    return {(size.x - width) * 0.5, center - (compact ? 32 : 10) + row * (compact ? 44 : 56),
            width, compact ? 36.0 : 44.0};
}

void LogicSandboxProject::DrawMenu(pixie::ScreenCanvas& screen) {
    const auto size = screen.Size();
    const pxColorRgba background(10, 14, 21), grid(16, 23, 32), border(37, 55, 65), accent(91, 202, 178);
    screen.Rect({0, 0}, size, background);
    for (double x = 0; x < size.x; x += 48) screen.Rect({x, 0}, {1, size.y}, grid);
    for (double y = 0; y < size.y; y += 48) screen.Rect({0, y}, {size.x, 1}, grid);
    const bool compact = size.y < 474;
    const double width = std::min(444.0, size.x - 40.0);
    const double height = compact ? 308 : 440;
    const pxPoint origin((size.x - width) * 0.5, (size.y - height) * 0.5);
    screen.Rect(origin, {width, height}, border);
    screen.Rect(origin + pxVec2(1, 1), {width - 2, height - 2}, pxColorRgba(15, 21, 30));
    screen.Rect(origin, {width, 3}, accent);
    const auto centered = [&](std::string_view text, double y, double fontSize, pxColorRgba color) {
        const pixie::TextStyle style{"assets/inter-regular.ttf", fontSize, color};
        const auto measured = screen.MeasureText(text, style);
        screen.Text(text, {(size.x - measured.x) * 0.5, y}, style);
    };
    if (!compact) {
        const double x = size.x * 0.5, y = origin.y + 57;
        for (const auto left : {x - 67, x + 16}) screen.Rect({left, y - 1}, {51, 2}, {238, 191, 81});
        screen.Sprite("assets/power-on-64.png", {x - 100, y - 18}, {36, 36});
        screen.Sprite("assets/gate-buf-64.png", {x - 22, y - 22}, {44, 44});
        screen.Sprite("assets/lamp-on-64.png", {x + 64, y - 18}, {36, 36});
    } else centered("DIGITAL LOGIC LAB", origin.y + 16, 11, accent);
    centered(pauseMenu_ ? "Session paused" : "LogicSandbox", origin.y + (compact ? 37 : 95), compact ? 26 : 33, {228, 238, 242});
    centered(pauseMenu_ ? "Your circuit is ready to resume." : "Build circuits and follow signals from gate to chip.",
             origin.y + (compact ? 77 : 145), 13, {155, 177, 193});
    if (!compact) screen.Rect(origin + pxVec2(62, 184), {width - 124, 1}, border);
    for (int i = 0; i < (pauseMenu_ ? 2 : 3); ++i) {
        const auto r = MenuButtonRect(size, i);
        const bool hovered = r.Contains(menuCursor_);
        if (pauseMenu_ && i == 0) centered("SIMULATION PAUSED", r.y + r.height + (compact ? 11 : 20), 10, {112, 137, 145});
        screen.Rect({r.x, r.y}, {r.width, r.height}, i == 0 ? (hovered ? pxColorRgba(128, 229, 205) : accent)
            : hovered ? pxColorRgba(35, 58, 70) : pxColorRgba(25, 36, 49));
        centered(i == 0 ? (pauseMenu_ ? "Resume" : "Start sandbox") : i == 2 ? "Explore examples" : "Quit",
                 r.y + r.height * 0.5 - 10, 16, i == 0 ? background : pxColorRgba(198, 216, 229));
    }
    const auto shortcut = MenuButtonRect(size, 3);
    centered(pauseMenu_ ? "Esc to resume" : "C    Browse the component catalog", shortcut.y + 7, 12,
             !pauseMenu_ && shortcut.Contains(menuCursor_) ? accent : pxColorRgba(146, 175, 193));
}

// The engine's player and the editor create the game through this.
std::unique_ptr<pixie::Project> pixie::CreateProject() {
    return std::make_unique<LogicSandboxProject>();
}
