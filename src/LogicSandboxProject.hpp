#pragma once

#include "Sandbox.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/SceneProject.hpp"

// The logic sandbox as the engine sees it: its circuit is the project's scene (pieces and wires), and
// the game adds the signals' step, the player's gestures, the pins, the hotbar, and the player's own
// save of the circuit (Ctrl + S, Ctrl + O). The editor shows and saves Piece and Wire; the signals'
// state is the game's and is not saved.
class LogicSandboxProject final : public pixie::SceneProject {
public:
    LogicSandboxProject();

    std::string_view Name() const override { return "LogicSandbox"; }
    pxColorRgba Background() const override { return pxColorRgba(14, 17, 26); }

    void Describe(pixie::ComponentTypes& types) const override;
    void Build(pixie::World& world, pixie::Camera2D& camera) override;
    void BeforeStep(pixie::World& world, pixie::Camera2D& camera, const pixie::Input& input) override;
    void DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) override;
    void DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) override;

    Sandbox& GetSandbox() { return sandbox_; }

private:
    // Readies the circuit in the World, built or just loaded: each piece's look, every wire routed
    // (those whose ends are gone removed) and dark, and the player's gestures forgotten. Signals
    // start on the next step.
    void PrepareCircuit(pixie::World& world);
    // Does what the player asked: save, load, copy, paste, or make or place a template.
    void Run(pixie::World& world, const Command& command);

    // How far the Paste button moves each paste from the copy, in world units.
    static constexpr double kPasteStep = 32.0;

    Sandbox sandbox_;
    // Pastes by button since the last copy.
    int pastes_ = 0;
    // The engine's component types and the game's, which saving and loading the circuit need: the
    // World does not carry the session's.
    pixie::ComponentTypes types_;
};
