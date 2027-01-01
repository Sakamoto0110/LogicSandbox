#pragma once
#include "Signals.hpp"

#include "pixie/platform/Input.hpp"
#include "pixie/runtime/Entity.hpp"

#include <pixie/math/pxVec.hpp>
#include <pixie/pxRect.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pixie {
class ScreenCanvas;
class World;
}

// The circuit's numbers on screen, and the signal's speed:
//
// - top left, under the toolbar: two boxes taking A and B in decimal, Compute, which sets the input
//   switches labelled A0, A1, ... and B0, B1, ... to them (Cin off), and Reset, which switches every
//   one of them off; hovering a box tells its limits, from the switches the circuit has; under them,
//   two read-only boxes with the number A's bits and B's bits hold now, in binary;
// - top right: "result:" and a read-only box with the number the lights labelled S0, S1, ... show,
//   and under it a warning when the sum overflows (Cout is lit), with the full value;
// - under them, a slider for how fast a change runs down a wire, and Pause (Run while paused) and
//   Step, which runs one step of a paused circuit.
//
// It reads the input before the sandbox: a click on it, or keys typed into a box, are its own.
class Panel {
public:
    // A box, by its place: A (0) or B (1).
    static constexpr int kBoxA = 0;
    static constexpr int kBoxB = 1;

    // Reads the host's input; true when the panel took it, so the sandbox should not see it. `view` is
    // the view's size in pixels; a message for the player goes to `say`.
    bool Update(pixie::World& world, const pixie::Input& input, pxVec2 view, std::string& say);
    void Draw(pixie::World& world, pixie::ScreenCanvas& screen);
    // Numeric forwarding tools are opt-in diagnostics; normal play uses the circuit's own controls.
    bool NumberToolsVisible() const { return numberTools_; }
    void SetNumberToolsVisible(bool visible) { numberTools_ = visible; if (!visible) focus_.reset(); }

    // The slider's speed, kSignalSpeed at its middle: the circuit runs speed / kSignalSpeed times as
    // fast as at the default, gates and wires alike; a wire takes kWireTime * kSignalSpeed / speed
    // seconds of the frames' time.
    double SignalSpeed() const { return speed_; }
    void SetSignalSpeed(double speed);
    static constexpr double kMinSpeed = 15.0;

    // Whether the wires are slow: the slider at its slow end, where every wire takes
    // kWireTime * kSignalSpeed / kMinSpeed seconds and a signal arrives when its color reaches the end,
    // so the circuit runs slowly; else the slider's speed, at first the fastest. The checkbox under
    // "show wires" switches between the slider's two ends.
    bool SlowWires() const { return speed_ <= kMinSpeed; }
    void SetSlowWires(bool on) { SetSignalSpeed(on ? kMinSpeed : kMaxSpeed); }

    // Whether wires are drawn: hidden, they still carry their signals, each in kWireTime.
    bool ShowWires() const { return showWires_; }
    void SetShowWires(bool on) { showWires_ = on; }

    // Whether the signals are paused, and the steps asked for while they are, taken one at a time.
    bool Paused() const { return paused_; }
    void TogglePause() { paused_ = !paused_; steps_ = 0; }
    void RequestStep() { ++steps_; }
    bool TakeStep();
    static constexpr double kMaxSpeed = 3840.0;

    // The text typed in a box, and the box taking keys, if any.
    const std::string& Text(int box) const { return text_[static_cast<std::size_t>(box)]; }
    std::optional<int> Focus() const { return focus_; }

    // The switches and lights the panel works with: input ports labelled A<i>, B<i>, and Cin, and output
    // ports labelled S<i> and Cout, at the top of the circuit; a bit with no port is empty. A circuit
    // with no A<i> switch but output ports labelled A<i> keeps A itself (a calculator's register): A
    // is read off those lights, and its box only shows it; likewise B.
    struct Bits {
        std::vector<pixie::Entity> a;
        std::vector<pixie::Entity> b;
        std::vector<pixie::Entity> s;
        pixie::Entity cin;
        pixie::Entity cout;
        // An output port labelled NEG: lit, the result is below 0 and S0.. its size.
        pixie::Entity negative;
        bool lightsA = false;
        bool lightsB = false;
        bool Lights(int box) const { return box == 0 ? lightsA : lightsB; }
    };
    static Bits FindBits(pixie::World& world);

    // The number `bits` make, each lit one its 1.
    static std::uint64_t ValueOf(const std::vector<pixie::Entity>& bits);

    // What the lights show: the number S0, S1, ... make; whether Cout is lit (an overflow), and the
    // value with it; and whether nothing is left to happen in the circuit.
    struct Result {
        bool any = false;
        std::uint64_t value = 0;
        bool negative = false;
        bool overflow = false;
        std::uint64_t full = 0;
        bool settled = true;
        int bits = 0;
    };
    static Result ReadResult(pixie::World& world);

    // What `bits` hold now, in binary, highest bit first, in groups of four: "0b0110 0100"; past 32
    // bits, the lowest 32 after "...". "-" when there are none.
    static std::string Binary(const std::vector<pixie::Entity>& bits);

    // Sets the switches to A and B as typed (empty: 0), Cin off; refuses, in `say`, a number the
    // switches cannot hold. A circuit that keeps A and B itself has its buttons labelled "compute"
    // pressed instead. Reset switches every A, B, and Cin off.
    bool Compute(pixie::World& world, std::string& say);
    void Reset(pixie::World& world, std::string& say);

    // Where things are, in view pixels, for a view of `view` pixels.
    static pxRect BoxRect(int box);
    static pxRect BinaryRect(int box);
    static pxRect ComputeRect();
    static pxRect ResetRect();
    static pxRect ResultRect(pxVec2 view);
    static pxRect SliderRect(pxVec2 view);
    static pxRect PauseRect(pxVec2 view);
    static pxRect StepRect(pxVec2 view);
    static pxRect WiresRect(pxVec2 view);
    static pxRect SlowRect(pxVec2 view);

private:
    void Type(const pixie::Input& input, pixie::World& world, std::string& say);
    void Slide(double x, pxVec2 view);

    std::string text_[2];
    std::optional<int> focus_;
    double speed_ = kSignalSpeed;
    bool showWires_ = true;
    bool paused_ = true;
    int steps_ = 0;
    bool sliding_ = false;
    bool numberTools_ = false;
    pxPoint cursor_;
    pxVec2 view_{1280.0, 720.0};
};
