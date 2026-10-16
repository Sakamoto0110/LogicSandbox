#pragma once

// The game without a window: a World built by the project, a camera over a 1280 x 720 view, and
// input written by hand, as the engine's host would write it, so tests click, press keys, and step.

#include "LogicSandboxProject.hpp"
#include "Pieces.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/PathRenderer.hpp"
#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <cmath>
#include <optional>

struct Rig {
    static constexpr double kStep = 1.0 / 60.0;

    LogicSandboxProject project;
    pixie::ComponentTypes types;
    pixie::World world{1};
    pixie::Camera2D camera;
    pixie::Input input;

    Rig() {
        pixie::DescribeRuntimeComponents(types);
        project.Describe(types);
        camera.SetViewport({1280, 720});
        project.Build(world, camera);
    }

    Sandbox& Game() { return project.GetSandbox(); }

    pxPoint Screen(pxPoint at) const { return camera.WorldToScreen(at); }

    // One frame of input: what the host gives the project before a step, then forgets presses.
    void Frame() {
        project.BeforeStep(world, camera, input);
        input.EndUpdate();
    }

    void MoveTo(pxPoint screen) {
        input.SetCursor(screen);
        Frame();
    }

    void Click(pxPoint screen, pixie::MouseButton button = pixie::MouseButton::Left) {
        input.SetCursor(screen);
        input.SetMouseButton(static_cast<int>(button), true);
        Frame();
        input.SetMouseButton(static_cast<int>(button), false);
        Frame();
    }

    // A press at `from`, moves to `to` in a few frames, and a release there.
    void DragTo(pxPoint from, pxPoint to) {
        input.SetCursor(from);
        input.SetMouseButton(0, true);
        Frame();
        for (int i = 1; i <= 4; ++i) {
            input.SetCursor(pxPoint::Lerp(from, to, i / 4.0));
            Frame();
        }
        input.SetMouseButton(0, false);
        Frame();
    }

    void Press(pixie::Key key) {
        input.SetKey(static_cast<int>(key), true);
        Frame();
        input.SetKey(static_cast<int>(key), false);
        Frame();
    }

    // A key pressed with Ctrl held, as Ctrl + S.
    void PressWithControl(pixie::Key key) {
        input.SetKey(static_cast<int>(pixie::Key::LeftControl), true);
        Press(key);
        input.SetKey(static_cast<int>(pixie::Key::LeftControl), false);
    }

    // Steps the World as a session plays it: the project's BeforeStep, then a fixed step.
    void Run(int steps) {
        for (int i = 0; i < steps; ++i) {
            project.BeforeStep(world, camera, input);
            world.Step(kStep, input);
            input.EndUpdate();
        }
    }

    // Chooses `kind` with its key (or its hotbar slot) and clicks at `at`, in world units.
    pixie::Entity Place(PieceKind kind, pxPoint at) {
        int slot = 0;
        while (Sandbox::kHotbar[static_cast<std::size_t>(slot)] != kind) {
            ++slot;
        }
        if (slot < 9) {
            Press(static_cast<pixie::Key>(static_cast<int>(pixie::Key::Num1) + slot));
        } else {
            const pxRect r = Sandbox::SlotRect(slot);
            Click(pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5));
        }
        Click(Screen(at));
        Press(pixie::Key::Escape);
        const auto selection = Game().Selection(world);
        return selection.empty() ? pixie::Entity{} : selection.front();
    }

    pxPoint OutputEnd(pixie::Entity piece) const { return Screen(GeometryOf(piece)->Output()->end); }
    pxPoint InputEnd(pixie::Entity piece, int index) const {
        return Screen(GeometryOf(piece)->inputs[static_cast<std::size_t>(index)].end);
    }

    // Clicks `from`'s output, the bends (in world units), and `to`'s input `index`.
    void Wire(pixie::Entity from, pixie::Entity to, int index, std::initializer_list<pxPoint> bends = {}) {
        Click(OutputEnd(from));
        for (const pxPoint bend : bends) {
            Click(Screen(bend));
        }
        Click(InputEnd(to, index));
    }

    int WireCount() {
        int count = 0;
        world.Each<const ::Wire>([&](pixie::Entity, const ::Wire&) { ++count; });
        return count;
    }

    bool Lit(pixie::Entity lamp) { return OutputOf(lamp); }
};

// The circuit the project's scene holds: two sources into an AND, the AND into a lamp through one
// bend. Returns the lamp.
inline pixie::Entity BuildDemo(Rig& rig) {
    const pixie::Entity a = rig.Place(PieceKind::Power, pxPoint(-256.0, -64.0));
    const pixie::Entity b = rig.Place(PieceKind::Power, pxPoint(-256.0, 64.0));
    const pixie::Entity gate = rig.Place(PieceKind::And, pxPoint(-64.0, 0.0));
    const pixie::Entity lamp = rig.Place(PieceKind::Lamp, pxPoint(176.0, -112.0));
    rig.Wire(a, gate, 0);
    rig.Wire(b, gate, 1);
    rig.Wire(gate, lamp, 0, {pxPoint(96.0, 0.0)});
    return lamp;
}
