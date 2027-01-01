#pragma once

#include "Sandbox.hpp"
#include "EditHistory.hpp"
#include "ProgramEditor.hpp"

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
    bool QuitRequested() const { return quitRequested_; }
    void SetMenusEnabled(bool on) { menusEnabled_ = on; startMenu_ = on; pauseMenu_ = false; }
    bool MenuVisible() const { return menusEnabled_ && (startMenu_ || pauseMenu_); }
    static pxRect MenuButtonRect(pxVec2 size, int index);

    void Describe(pixie::ComponentTypes& types) const override;
    void Build(pixie::World& world, pixie::Camera2D& camera) override;
    void BeforeStep(pixie::World& world, pixie::Camera2D& camera, const pixie::Input& input) override;
    void DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) override;
    void DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) override;

    Sandbox& GetSandbox() { return sandbox_; }
    const cpu8::ProgramEditor& ProgramEditor() const { return programEditor_; }
    // Only an explicit tool or test request restores the last circuit. The player always starts
    // with the project's start scene, even if a large example was the last thing opened.
    void SetReopenLast(bool on) { reopenLast_ = on; }
    // Tests can opt out of player-data initialization independently of reopening a circuit.
    void SetInitializeLibrary(bool on) { initializeLibrary_ = on; }

private:
    // Readies the circuit in the World, built or just loaded: each piece's look, every wire routed
    // (those whose ends are gone removed) and dark, and the player's gestures forgotten. Signals
    // start on the next step.
    void PrepareCircuit(pixie::World& world);
    void RefreshTemplates();
    // Does what the player asked: save, load, copy, paste, or make or place a template.
    void Run(pixie::World& world, const Command& command, pixie::Camera2D& camera);

    // Loads the circuit last loaded or saved, if it is still there, and frames it.
    void ReopenLast(pixie::World& world, pixie::Camera2D& camera);

    // How far the Paste button moves each paste from the copy, in world units.
    static constexpr double kPasteStep = 32.0;
    bool reopenLast_ = false;
    // Reopening waits for the first step after Build.
    bool reopenPending_ = false;
    bool initializeLibrary_ = true;
    bool libraryPending_ = false;
    // The wires' visibility last applied, and how many wires there were.
    bool wiresShown_ = true;
    std::size_t wireCount_ = 0;

    Sandbox sandbox_;
    cpu8::ProgramEditor programEditor_;
    bool HandleProgram(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input);
    EditHistory history_;
    bool menusEnabled_ = true;
    bool startMenu_ = true;
    bool pauseMenu_ = false;
    bool quitRequested_ = false;
    bool pausedBeforeMenu_ = true;
    std::optional<Command> pendingImport_;
    int loadingFrames_ = 0;
    pxPoint menuCursor_;
    void DrawMenu(pixie::ScreenCanvas& screen);
    // Pastes by button since the last copy.
    int pastes_ = 0;
    // The circuit's own time not yet stepped, in seconds: the frames' time scaled by the signal's speed.
    double circuitTime_ = 0.0;
    // The engine's component types and the game's, which saving and loading the circuit need: the
    // World does not carry the session's.
    pixie::ComponentTypes types_;
};
