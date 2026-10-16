#include "LogicSandboxProject.hpp"

#include "Chips.hpp"
#include "Library.hpp"
#include "Pieces.hpp"
#include "Saves.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/World.hpp"

#include <format>
#include <memory>

LogicSandboxProject::LogicSandboxProject() {
    pixie::DescribeRuntimeComponents(types_);
    Describe(types_);
}

void LogicSandboxProject::Describe(pixie::ComponentTypes& types) const {
    DescribePiece(types);
    DescribeWire(types);
    DescribeChips(types);
}

void LogicSandboxProject::PrepareCircuit(pixie::World& world) {
    world.Each<Piece>([](pixie::Entity piece, Piece&) { UpdateLook(piece, false); });
    RouteAllWires(world, true);
    PlaceContents(world, nullptr);
    // Signals start from nothing: every wire dark until a change runs down it.
    world.Each<const Wire, pixie::Path>([](pixie::Entity, const Wire&, pixie::Path& path) {
        path.color = kLow;
        path.fillColor = kLow;
        path.fill = 0.0;
    });
    sandbox_.Reset();
    sandbox_.SetTemplates(ListTemplates(TemplatesFolder(Name())));
}

void LogicSandboxProject::Build(pixie::World& world, pixie::Camera2D& camera) {
    // The scene's pieces and wires are in the World already.
    pixie::SceneProject::Build(world, camera);
    PrepareCircuit(world);
    world.AddSystem(pixie::SystemPhase::PostUpdate, "signals",
                    [this](pixie::World& w, const pixie::FrameTime& time, const pixie::Input&) {
                        if (StepSignals(w, time.delta).lampsLit > 0) {
                            sandbox_.LampLit(w);
                        }
                    });
}

void LogicSandboxProject::BeforeStep(pixie::World& world, pixie::Camera2D& camera, const pixie::Input& input) {
    // The middle button pans and the wheel zooms, as in every view.
    pixie::SceneProject::BeforeStep(world, camera, input);
    sandbox_.Update(world, camera, input);
    if (sandbox_.TakeTemplatesWanted()) {
        sandbox_.SetTemplates(ListTemplates(TemplatesFolder(Name())));
    }
    if (sandbox_.TakeSavesWanted()) {
        sandbox_.SetSaves(ListSaves(SavesFolder(Name())));
    }
    if (const std::optional<Command> command = sandbox_.TakeCommand()) {
        Run(world, *command);
    }
}

void LogicSandboxProject::Run(pixie::World& world, const Command& command) {
    switch (command.action) {
    case Action::Delete:
        break;
    case Action::New:
        ClearCircuit(world);
        PrepareCircuit(world);
        sandbox_.Say(world, "A new, empty circuit.");
        break;
    case Action::Save:
        sandbox_.Say(world, SaveToLibrary(world, types_, sandbox_.Selection(world), command.name, SavesFolder(Name())).message);
        sandbox_.SetSaves(ListSaves(SavesFolder(Name())));
        break;
    case Action::Load: {
        if (!command.save) {
            break;
        }
        std::vector<pixie::Entity> added;
        const SaveReport report = LoadFromLibrary(world, types_, *command.save, command.at.value_or(pxPoint(0.0, 0.0)), added);
        if (report.ok) {
            PrepareCircuit(world);
            if (!command.save->whole) {
                sandbox_.SelectOnly(added);
            }
        }
        sandbox_.Say(world, report.message);
        break;
    }
    case Action::Template:
        sandbox_.Say(world, SaveTemplate(world, types_, sandbox_.Selection(world), command.name, TemplatesFolder(Name())).message);
        sandbox_.SetTemplates(ListTemplates(TemplatesFolder(Name())));
        break;
    case Action::Place: {
        const std::vector<pixie::Entity> placed = command.at ? PlaceTemplate(world, types_, command.file, *command.at) : std::vector<pixie::Entity>{};
        if (placed.empty()) {
            sandbox_.Say(world, std::format("Could not place \"{}\": its file cannot be read.", command.name));
            sandbox_.SetTemplates(ListTemplates(TemplatesFolder(Name())));
            break;
        }
        sandbox_.SelectOnly(placed);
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
        PlaceContents(world, nullptr);
        sandbox_.SelectOnly(pasted);
        sandbox_.Say(world, pasted.empty() ? "Could not paste the copy." : "Pasted.");
        break;
    }
    }
}

void LogicSandboxProject::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    // A piece moved by a tool (the editor, in edit mode) takes its wires along. Wires whose ends a
    // tool removed are kept, so its undo brings the piece back wired. Chips carry their content, shown
    // when they are open on screen.
    RouteAllWires(world, false, false);
    PlaceContents(world, &camera);
    sandbox_.DrawOverlay(world, shapes, camera);
}

void LogicSandboxProject::DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) {
    sandbox_.DrawScreen(world, screen);
}

// The engine's player and the editor create the game through this.
std::unique_ptr<pixie::Project> pixie::CreateProject() {
    return std::make_unique<LogicSandboxProject>();
}
