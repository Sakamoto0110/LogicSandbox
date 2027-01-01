#include "Check.hpp"
#include "Memory.hpp"

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

namespace {

std::filesystem::path Folder() {
    return TemplatesFolder("LogicSandbox");
}

bool Built() {
    static const bool built = codec::BuildEvery(Folder()) && memory::BuildEvery(Folder());
    return built;
}

// The signal speeds the latches, the flip-flops, and the register are tried at: the slider's slowest,
// the default, and its fastest. The slider scales the circuit's time, so a circuit does the same at
// each; the shift register and the counter, made of the same dffs, are tried at the default.
constexpr double kSpeeds[] = {Panel::kMinSpeed, kSignalSpeed, Panel::kMaxSpeed};

// A chip of `name` with a switch on each input and a light on each output, by their ports' labels.
struct Bench {
    Rig rig;
    pixie::Entity chip;
    std::map<std::string, pixie::Entity> in;
    std::map<std::string, pixie::Entity> out;

    Bench(std::string_view name, double speed) {
        rig.Game().GetPanel().SetSignalSpeed(speed);
        chip = adder::Place(rig, name, Folder(), pxPoint(0.0, 0.0));
        if (!chip) {
            return;
        }
        const PieceGeometry geometry = *GeometryOf(chip);
        const ChipPorts ports = PortsOf(rig.world, chip);
        for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
            const pxPoint pin = geometry.inputs[i].end;
            const std::string label = ports.inputs[i].Get<Piece>().label;
            in[label] = adder::Port(rig, PieceKind::In, pxPoint(pin.x - 96.0, pin.y), label);
            adder::Wire(rig, in[label], 0, chip, static_cast<int>(i));
        }
        for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
            const pxPoint pin = geometry.outputs[i].end;
            const std::string label = ports.outputs[i].Get<Piece>().label;
            out[label] = adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 96.0, pin.y), label);
            adder::Wire(rig, chip, static_cast<int>(i), out[label], 0);
        }
        Settle();
    }

    // Runs until nothing is left to happen; false when it never quiets (an oscillation).
    bool Settle() {
        rig.Run(2);
        for (int step = 0; step < 200000; ++step) {
            if (adder::Quiet(rig)) {
                return true;
            }
            rig.Run(1);
        }
        return false;
    }

    bool Set(const std::string& label, bool on) {
        in.at(label).Get<Piece>().on = on;
        adder::Mark(in.at(label));
        return Settle();
    }

    // `label` up, then down.
    bool Pulse(const std::string& label) {
        return Set(label, true) && Set(label, false);
    }

    bool Q(const std::string& label = "Q") { return OutputOf(out.at(label)); }

    // The lights Q0.. as a number.
    int Value(int bits) {
        int value = 0;
        for (int i = 0; i < bits; ++i) {
            value |= Q(std::format("Q{}", i)) ? 1 << i : 0;
        }
        return value;
    }
};

} // namespace

// Every memory template is built, and saved with no two wires from different outputs touching.
TEST(TheMemoriesAreBuiltWithoutCrossings) {
    CHECK(Built());
    for (const std::string_view name : memory::kNames) {
        CHECK(std::filesystem::exists(Folder() / (std::string(name) + ".json")));
    }
}

// Each memory starts at rest when it is placed: its latches settle in one state at once, instead of
// their gates flipping together forever.
TEST(EachMemoryStartsAtRest) {
    CHECK(Built());
    for (const std::string_view name : memory::kNames) {
        Rig rig;
        CHECK(adder::Place(rig, name, Folder(), pxPoint(0.0, 0.0)));
        rig.Run(4);
        if (!adder::Quiet(rig)) {
            std::fprintf(stderr, "%s does not start at rest\n", std::string(name).c_str());
        }
        CHECK(adder::Quiet(rig));
    }
    Rig rig;
    memory::BuildDemo(rig, Folder());
    rig.Run(4);
    CHECK(adder::Quiet(rig));
}

// S sets Q, R resets it, and with both at 0 it holds; nQ is its inverse.
TEST(AnSrLatchHolds) {
    CHECK(Built());
    for (const double speed : kSpeeds) {
        Bench bench(memory::kSrLatch, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("S"));
        CHECK(bench.Q() && !bench.Q("nQ"));
        CHECK(bench.Pulse("R"));
        CHECK(!bench.Q() && bench.Q("nQ"));
        CHECK(bench.Pulse("S"));
        CHECK(bench.Q() && !bench.Q("nQ"));
    }
}

// While E is 1, Q follows D; when E falls it holds.
TEST(ADLatchFollowsThenHolds) {
    CHECK(Built());
    for (const double speed : kSpeeds) {
        Bench bench(memory::kDLatch, speed);
        CHECK(bench.chip);
        CHECK(bench.Set("E", true) && bench.Set("D", true));
        CHECK(bench.Q() && !bench.Q("nQ"));
        CHECK(bench.Set("D", false));
        CHECK(!bench.Q());
        CHECK(bench.Set("D", true) && bench.Set("E", false) && bench.Set("D", false));
        CHECK(bench.Q());
    }
}

// Q takes D when CLK rises, and only then; CLR clears it.
TEST(ADffTakesDOnTheRisingClock) {
    CHECK(Built());
    for (const double speed : kSpeeds) {
        Bench bench(memory::kDff, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("CLR"));
        CHECK(!bench.Q() && bench.Q("nQ"));
        CHECK(bench.Set("D", true));
        CHECK(!bench.Q());
        CHECK(bench.Set("CLK", true));
        CHECK(bench.Q());
        CHECK(bench.Set("D", false));
        CHECK(bench.Q());
        CHECK(bench.Set("CLK", false));
        CHECK(bench.Q());
        CHECK(bench.Pulse("CLK"));
        CHECK(!bench.Q());
        CHECK(bench.Set("D", true) && bench.Pulse("CLK") && bench.Q());
        CHECK(bench.Pulse("CLR"));
        CHECK(!bench.Q());
    }
}

// With T at 1, Q turns over at each rising clock; at 0, it holds.
TEST(ATFlipFlopToggles) {
    CHECK(Built());
    for (const double speed : kSpeeds) {
        Bench bench(memory::kTff, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("CLR") && !bench.Q());
        CHECK(bench.Set("T", true));
        CHECK(bench.Pulse("CLK") && bench.Q());
        CHECK(bench.Pulse("CLK") && !bench.Q());
        CHECK(bench.Pulse("CLK") && bench.Q());
        CHECK(bench.Set("T", false) && bench.Pulse("CLK") && bench.Q());
    }
}

// A register takes its D bits at the rising clock, holds them, and clears.
TEST(ARegisterLoadsHoldsAndClears) {
    CHECK(Built());
    for (const double speed : kSpeeds) {
        Bench bench(memory::kRegister4, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("CLR") && bench.Value(4) == 0);
        CHECK(bench.Set("D0", true) && bench.Set("D1", true) && bench.Set("D3", true));
        CHECK(bench.Value(4) == 0);
        CHECK(bench.Pulse("CLK") && bench.Value(4) == 0b1011);
        CHECK(bench.Set("D0", false) && bench.Set("D2", true));
        CHECK(bench.Value(4) == 0b1011);
        CHECK(bench.Pulse("CLK") && bench.Value(4) == 0b1110);
        CHECK(bench.Pulse("CLR") && bench.Value(4) == 0);
    }
}

// At each rising clock every bit takes the one before it, Q0 takes SI.
TEST(AShiftRegisterShifts) {
    CHECK(Built());
    for (const double speed : {kSignalSpeed}) {
        Bench bench(memory::kShift8, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("CLR") && bench.Value(8) == 0);
        for (const bool bit : {true, false, true, true}) {
            CHECK(bench.Set("SI", bit) && bench.Pulse("CLK"));
        }
        // In order 1, 0, 1, 1: the last one in is Q0.
        CHECK(bench.Value(8) == 0b1011);
        CHECK(bench.Set("SI", false));
        for (int i = 0; i < 4; ++i) {
            CHECK(bench.Pulse("CLK"));
        }
        CHECK(bench.Value(8) == 0b10110000);
        CHECK(bench.Pulse("CLR") && bench.Value(8) == 0);
    }
}

// The counter counts the clock's rises, and wraps at 16.
TEST(ACounterCounts) {
    CHECK(Built());
    for (const double speed : {kSignalSpeed}) {
        Bench bench(memory::kCounter4, speed);
        CHECK(bench.chip);
        CHECK(bench.Pulse("CLR") && bench.Value(4) == 0);
        for (int i = 1; i <= 11; ++i) {
            CHECK(bench.Pulse("CLK"));
        }
        CHECK(bench.Value(4) == 11);
        for (int i = 0; i < 8; ++i) {
            CHECK(bench.Pulse("CLK"));
        }
        CHECK(bench.Value(4) == 3);
        CHECK(bench.Pulse("CLR") && bench.Value(4) == 0);
    }
}

// A button is 1 while held and, after a quick click, for kButtonHold and until the circuit settles; a
// probe keeps its last steps.
TEST(AButtonPulsesAndAProbeTraces) {
    Rig rig;
    const pixie::Entity button = rig.Place(PieceKind::Button, pxPoint(0.0, 0.0));
    const pixie::Entity probe = rig.Place(PieceKind::Probe, pxPoint(256.0, 0.0));
    CHECK(button && probe);
    CHECK(GeometryOf(button)->inputs.empty() && GeometryOf(button)->outputs.size() == 1);
    CHECK(GeometryOf(probe)->inputs.size() == 4 && GeometryOf(probe)->outputs.empty());
    rig.Wire(button, probe, 0);
    rig.Run(4);
    CHECK(!OutputOf(button));
    // A click: down and up before a step, still a pulse.
    rig.Click(rig.Screen(button.Get<pixie::Transform2D>().position));
    rig.Run(1);
    CHECK(OutputOf(button));
    rig.Run(static_cast<int>(kButtonHold * 60.0) + 2);
    CHECK(!OutputOf(button));
    // Up to a full window, the pulse still in it.
    rig.Run(static_cast<int>(kProbeSteps - probe.Get<PieceState>().trace.size()));
    const auto& trace = probe.Get<PieceState>().trace;
    CHECK(trace.size() == kProbeSteps);
    bool high = false;
    for (const std::uint8_t sample : trace) {
        high = high || (sample & 1) != 0;
    }
    CHECK(high);
}

// Paused, the signals wait; Step runs one step at a time.
TEST(PauseAndStep) {
    Rig rig;
    const pixie::Entity clock = rig.Place(PieceKind::Clock, pxPoint(0.0, 0.0));
    CHECK(clock);
    rig.Run(2);
    rig.Press(pixie::Key::Space);
    CHECK(rig.Game().GetPanel().Paused());
    const double elapsed = clock.Get<PieceState>().elapsed;
    rig.Run(30);
    CHECK(clock.Get<PieceState>().elapsed == elapsed);
    rig.Press(pixie::Key::Period);
    rig.Run(5);
    CHECK(std::abs(clock.Get<PieceState>().elapsed - elapsed - Rig::kStep) < 1e-9);
    rig.Press(pixie::Key::Space);
    rig.Run(5);
    CHECK(!rig.Game().GetPanel().Paused() && clock.Get<PieceState>().elapsed > elapsed + 2.0 * Rig::kStep);
}
