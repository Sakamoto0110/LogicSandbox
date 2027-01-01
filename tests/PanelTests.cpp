#include "Adder.hpp"
#include "Check.hpp"
#include "Rig.hpp"

#include "Panel.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

const pxVec2 kView(1280.0, 720.0);

pxPoint Middle(const pxRect& r) {
    return pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5);
}

// Clicks box `box` and types `digits` into it.
void Enter(Rig& rig, int box, std::string_view digits) {
    rig.Click(Middle(Panel::BoxRect(box)));
    for (const char c : digits) {
        rig.Press(static_cast<pixie::Key>(static_cast<int>(pixie::Key::Num0) + (c - '0')));
    }
}

// The 8-bit adder's demo, its switches all off.
void AdderAtZero(Rig& rig) {
    const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
    std::error_code error;
    std::filesystem::remove_all(templates, error);
    CHECK(adder::BuildAll(templates));
    adder::BuildDemo8(rig, templates, 0, 0);
}

Panel::Result Settled(Rig& rig) {
    adder::Settle(rig, [] { return 0; });
    return Panel::ReadResult(rig.world);
}

bool AllOff(Rig& rig) {
    const Panel::Bits bits = Panel::FindBits(rig.world);
    bool off = !bits.cin.Get<Piece>().on;
    for (const auto* ports : {&bits.a, &bits.b}) {
        for (const pixie::Entity port : *ports) {
            off = off && !port.Get<Piece>().on;
        }
    }
    return off;
}

} // namespace

// The panel finds the adder's switches and lights by their labels.
TEST(ThePanelFindsTheBitsByTheirLabels) {
    Rig rig;
    AdderAtZero(rig);
    const Panel::Bits bits = Panel::FindBits(rig.world);
    CHECK(bits.a.size() == 8 && bits.b.size() == 8 && bits.s.size() == 8 && bits.cin && bits.cout);
    const Panel::Result result = Settled(rig);
    CHECK(result.any && result.bits == 8 && result.value == 0 && !result.overflow && result.settled);
}

// Typed numbers, then Compute: the switches take them, and the lights add them; a sum past 8 bits is
// still computed, its overflow flagged with the full value.
TEST(ComputeSetsTheSwitchesAndTheResultReadsTheLights) {
    Rig rig;
    AdderAtZero(rig);
    Enter(rig, Panel::kBoxA, "100");
    Enter(rig, Panel::kBoxB, "55");
    CHECK(rig.Game().GetPanel().Text(Panel::kBoxA) == "100" && rig.Game().GetPanel().Text(Panel::kBoxB) == "55");
    rig.Click(Middle(Panel::ComputeRect()));
    CHECK(rig.Game().Message() == "Computing 100 + 55.");
    Panel::Result result = Settled(rig);
    CHECK(result.value == 155 && !result.overflow);

    // Enter computes too, from the box being typed in.
    rig.Click(Middle(Panel::BoxRect(Panel::kBoxA)));
    for (int i = 0; i < 3; ++i) {
        rig.Press(pixie::Key::Backspace);
    }
    Enter(rig, Panel::kBoxA, "200");
    Enter(rig, Panel::kBoxB, "");
    for (int i = 0; i < 2; ++i) {
        rig.Press(pixie::Key::Backspace);
    }
    Enter(rig, Panel::kBoxB, "100");
    rig.Press(pixie::Key::Enter);
    result = Settled(rig);
    CHECK(result.value == 44 && result.overflow && result.full == 300);
}

// A number the switches cannot hold is refused, with the limits; nothing changes.
TEST(ANumberPastTheLimitsIsRefused) {
    Rig rig;
    AdderAtZero(rig);
    Enter(rig, Panel::kBoxA, "256");
    rig.Click(Middle(Panel::ComputeRect()));
    CHECK(rig.Game().Message().find("0 to 255") != std::string::npos && AllOff(rig));
}

// Reset switches every bit off, and the result goes back to 0.
TEST(ResetSwitchesEveryBitOff) {
    Rig rig;
    AdderAtZero(rig);
    Enter(rig, Panel::kBoxA, "255");
    Enter(rig, Panel::kBoxB, "255");
    rig.Click(Middle(Panel::ComputeRect()));
    CHECK(Settled(rig).full == 510);
    rig.Click(Middle(Panel::ResetRect()));
    CHECK(AllOff(rig) && rig.Game().GetPanel().Text(Panel::kBoxA).empty());
    const Panel::Result result = Settled(rig);
    CHECK(result.value == 0 && !result.overflow);
}

// Keys typed into a box are not the hotbar's, and clicks on the panel place nothing.
TEST(ThePanelKeepsItsKeysAndClicks) {
    Rig rig;
    Enter(rig, Panel::kBoxA, "3");
    CHECK(!rig.Game().Tool() && rig.Game().GetPanel().Focus() == Panel::kBoxA);
    rig.Press(pixie::Key::Escape);
    CHECK(!rig.Game().GetPanel().Focus());
    rig.Press(pixie::Key::Num3);
    CHECK(rig.Game().Tool() == PieceKind::And);
    rig.Click(Middle(Panel::ResetRect()));
    rig.Click(Middle(Panel::ResultRect(kView)));
    int pieces = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++pieces; });
    CHECK(pieces == 0);
    // Without a circuit to compute, Compute says why.
    rig.Click(Middle(Panel::ComputeRect()));
    CHECK(rig.Game().Message().starts_with("Nothing to compute"));
}

// The slider sets the signal's speed, from a sixteenth to sixteen times the default, and the circuit
// settles sooner when it is faster.
TEST(TheSliderSetsTheSignalsSpeed) {
    Rig rig;
    const pxRect track = Panel::SliderRect(kView);
    rig.DragTo(Middle(track), pxPoint(track.x - 50.0, track.y + 8.0));
    CHECK(std::abs(rig.Game().GetPanel().SignalSpeed() - Panel::kMinSpeed) < 1e-9);
    rig.DragTo(pxPoint(track.x + 2.0, track.y + 8.0), pxPoint(track.x + track.width + 50.0, track.y + 8.0));
    CHECK(std::abs(rig.Game().GetPanel().SignalSpeed() - Panel::kMaxSpeed) < 1e-9);

    const auto stepsToSettle = [](double speed) {
        Rig adder;
        AdderAtZero(adder);
        adder.Game().GetPanel().SetSignalSpeed(speed);
        adder::Settle(adder, [] { return 0; });
        Enter(adder, Panel::kBoxA, "255");
        Enter(adder, Panel::kBoxB, "1");
        adder.Click(Middle(Panel::ComputeRect()));
        int steps = 0;
        while (!adder::Quiet(adder) && steps < 100000) {
            adder.Run(1);
            ++steps;
        }
        CHECK(Panel::ReadResult(adder.world).full == 256);
        return steps;
    };
    // The slider scales the circuit's time, gates and wires alike: a sixteenth of the speed takes
    // sixteen times the frames.
    const int slow = stepsToSettle(Panel::kMinSpeed);
    const int normal = stepsToSettle(kSignalSpeed);
    const int fast = stepsToSettle(Panel::kMaxSpeed);
    std::fprintf(stderr, "frames to settle 255 + 1: %d at the slowest, %d at the default, %d at the fastest\n", slow, normal, fast);
    CHECK(std::abs(slow - 16 * normal) <= 16 && std::abs(16 * fast - normal) <= 16);
}

// Under A and B, their bits in binary, read off the circuit; a click there types into nothing.
TEST(TheBinaryBoxesShowTheBits) {
    Rig rig;
    CHECK(Panel::Binary(Panel::FindBits(rig.world).a) == "-");
    AdderAtZero(rig);
    Enter(rig, Panel::kBoxA, "100");
    Enter(rig, Panel::kBoxB, "55");
    rig.Click(Middle(Panel::ComputeRect()));
    Settled(rig);
    const Panel::Bits bits = Panel::FindBits(rig.world);
    CHECK(Panel::Binary(bits.a) == "0b0110 0100");
    CHECK(Panel::Binary(bits.b) == "0b0011 0111");
    rig.Click(Middle(Panel::BinaryRect(Panel::kBoxA)));
    CHECK(!rig.Game().GetPanel().Focus());
}

// A circuit that keeps A itself, on lights A0, A1, ...: the panel reads A off them, and its box only
// shows it.
TEST(ACircuitsOwnNumberIsReadOffItsLights) {
    Rig rig;
    std::vector<pixie::Entity> lights;
    for (int i = 0; i < 4; ++i) {
        pixie::Entity power = adder::Port(rig, PieceKind::In, pxPoint(-200.0, 60.0 * i), "");
        power.Get<Piece>().on = i == 0 || i == 2;
        lights.push_back(adder::Port(rig, PieceKind::Out, pxPoint(0.0, 60.0 * i), "A" + std::to_string(i)));
        adder::Wire(rig, power, 0, lights.back(), 0);
    }
    Settled(rig);
    const Panel::Bits bits = Panel::FindBits(rig.world);
    CHECK(bits.lightsA && !bits.lightsB && bits.a.size() == 4);
    CHECK(Panel::ValueOf(bits.a) == 5 && Panel::Binary(bits.a) == "0b0101");
    rig.Click(Middle(Panel::BoxRect(Panel::kBoxA)));
    CHECK(!rig.Game().GetPanel().Focus());
    // Compute presses the circuit's own compute button and sets no switch.
    const pixie::Entity compute = rig.Place(PieceKind::Button, pxPoint(0.0, 480.0));
    compute.Get<Piece>().label = "compute";
    rig.Run(2);
    CHECK(!OutputOf(compute));
    rig.Click(Middle(Panel::ComputeRect()));
    rig.Run(1);
    CHECK(OutputOf(compute));
    CHECK(OutputOf(lights[0]) && !OutputOf(lights[1]));
}

// The game starts at the fastest speed. The checkbox under Pause hides the wires, which still carry
// their signals in the same time: the adder settles 255 + 1 in as many steps either way.
TEST(WiresHideAndKeepTheirTime) {
    CHECK(std::abs(Panel().SignalSpeed() - kSignalSpeed) < 1e-9);
    CHECK(Panel().Paused());
    const auto stepsToSettle = [](bool hidden) {
        Rig rig;
        AdderAtZero(rig);
        if (hidden) {
            rig.Click(Middle(Panel::WiresRect(kView)));
            CHECK(!rig.Game().GetPanel().ShowWires());
        }
        adder::Settle(rig, [] { return 0; });
        Enter(rig, Panel::kBoxA, "255");
        Enter(rig, Panel::kBoxB, "1");
        rig.Click(Middle(Panel::ComputeRect()));
        int steps = 0;
        while (!Panel::ReadResult(rig.world).settled && steps < 100000) {
            rig.Run(1);
            ++steps;
        }
        CHECK(Panel::ReadResult(rig.world).value == 0 && Panel::ReadResult(rig.world).overflow);
        return steps;
    };
    CHECK(stepsToSettle(false) == stepsToSettle(true));
}

// The checkbox under "show wires" makes every wire slow (the slider's slow end: a signal arrives when
// its color reaches the end), and again fast (the fastest): a source's change reaches a light later.
TEST(SlowWiresTakeTheirTimeAndFastOnesDoNot) {
    const auto framesToLight = [](bool slow) {
        Rig rig;
        const pixie::Entity source = rig.Place(PieceKind::In, pxPoint(0.0, 0.0));
        const pixie::Entity light = rig.Place(PieceKind::Out, pxPoint(256.0, 0.0));
        rig.Wire(source, light, 0);
        if (slow) {
            rig.Click(Middle(Panel::SlowRect(kView)));
            CHECK(rig.Game().GetPanel().SlowWires() && std::abs(rig.Game().GetPanel().SignalSpeed() - Panel::kMinSpeed) < 1e-9);
            CHECK(rig.Game().Message().starts_with("Slow wires"));
        }
        adder::Settle(rig, [] { return 0; });
        source.Get<Piece>().on = true;
        adder::Mark(source);
        int frames = 0;
        while (!OutputOf(light) && frames < 100000) {
            rig.Run(1);
            ++frames;
        }
        return frames;
    };
    CHECK(framesToLight(true) > framesToLight(false));

    Rig rig;
    CHECK(!rig.Game().GetPanel().SlowWires());
    rig.Click(Middle(Panel::SlowRect(kView)));
    rig.Click(Middle(Panel::SlowRect(kView)));
    CHECK(!rig.Game().GetPanel().SlowWires() && std::abs(rig.Game().GetPanel().SignalSpeed() - Panel::kMaxSpeed) < 1e-9);
    CHECK(rig.Game().Message() == "Fast wires: the circuit runs at its fastest.");
}
