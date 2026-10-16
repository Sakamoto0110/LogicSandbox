#pragma once

#include "Sandbox.hpp"

#include "pixie/runtime/SceneProject.hpp"

// The logic sandbox as the engine sees it: its circuit is the project's scene (pieces and wires), and
// the game adds the signals' step, the player's gestures, the pins, and the hotbar. The editor shows
// and saves Piece and Wire; the signals' state is the game's and is not saved.
class LogicSandboxProject final : public pixie::SceneProject {
public:
    std::string_view Name() const override { return "LogicSandbox"; }
    pxColorRgba Background() const override { return pxColorRgba(14, 17, 26); }

    void Describe(pixie::ComponentTypes& types) const override;
    void Build(pixie::World& world, pixie::Camera2D& camera) override;
    void BeforeStep(pixie::World& world, pixie::Camera2D& camera, const pixie::Input& input) override;
    void DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) override;
    void DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) override;

    Sandbox& GetSandbox() { return sandbox_; }

private:
    Sandbox sandbox_;
};
