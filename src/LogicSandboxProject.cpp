#include "LogicSandboxProject.hpp"

#include "Pieces.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/World.hpp"

#include <memory>

void LogicSandboxProject::Describe(pixie::ComponentTypes& types) const {
    DescribePiece(types);
    DescribeWire(types);
}

void LogicSandboxProject::Build(pixie::World& world, pixie::Camera2D& camera) {
    // The scene's pieces and wires are in the World already.
    pixie::SceneProject::Build(world, camera);
    world.Each<Piece>([](pixie::Entity piece, Piece&) { UpdateLook(piece, false); });
    RouteAllWires(world, true);
    // Signals start from nothing: every wire dark until a change runs down it.
    world.Each<const Wire, pixie::Path>([](pixie::Entity, const Wire&, pixie::Path& path) {
        path.color = kLow;
        path.fillColor = kLow;
        path.fill = 0.0;
    });
    sandbox_.Reset();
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
}

void LogicSandboxProject::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    // A piece moved by a tool (the editor, in edit mode) takes its wires along. Wires whose ends a
    // tool removed are kept, so its undo brings the piece back wired.
    RouteAllWires(world, false);
    sandbox_.DrawOverlay(world, shapes, camera);
}

void LogicSandboxProject::DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) {
    sandbox_.DrawScreen(world, screen);
}

// The engine's player and the editor create the game through this.
std::unique_ptr<pixie::Project> pixie::CreateProject() {
    return std::make_unique<LogicSandboxProject>();
}
