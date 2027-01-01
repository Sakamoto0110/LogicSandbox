#pragma once

// Stage 2's anchor: memory, each a template of templates, down to gates:
//
// - "sr latch": R and S in, Q and nQ out; two NORs, each one's output into the other's input. The two
//   loops cross once, through a splitter;
// - "d latch": D and E in, Q and nQ out; while E is 1, Q follows D, and holds when E falls. An "sr
//   latch" with R = nD·E and S = D·E;
// - "dff": D, CLK, and CLR in, Q and nQ out; Q takes D when CLK rises, and holds otherwise; CLR at 1
//   clears it. Two "d latch"es, master and slave: the master open while CLK is 0, the slave while it
//   is 1, and both open with D held at 0 while CLR is 1;
// - "t flip-flop": T, CLK, and CLR in, Q and nQ out; Q turns over when CLK rises and T is 1. A "dff"
//   whose D is T xor Q;
// - "register 4" and "register 8": D0.., CLK, and CLR in, Q0.. out; a "dff" per bit, on one clock;
// - "shift register 8": SI, CLK, and CLR in, Q0..Q7 out; when CLK rises each bit takes the one before
//   it, Q0 takes SI. The clock runs right to left, so a later bit takes the one before it before that
//   one changes;
// - "counter 4": CLK and CLR in, Q0..Q3 out; counts CLK's rises. A ripple of "t flip-flop"s, each with
//   T held at 1 by a NOT with nothing in it, each clocked by the one before it falling.
//
// Built with the game's own functions, each saved only with no two wires from different outputs
// touching (codec::Save). Used by the tests and by logic-tests --write-saves.

#include "Codec.hpp"

#include <cstdint>
#include <filesystem>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

namespace memory {

inline constexpr std::string_view kSrLatch = "sr latch";
inline constexpr std::string_view kDLatch = "d latch";
inline constexpr std::string_view kDff = "dff";
inline constexpr std::string_view kTff = "t flip-flop";
inline constexpr std::string_view kRegister4 = "register 4";
inline constexpr std::string_view kRegister8 = "register 8";
inline constexpr std::string_view kShift8 = "shift register 8";
inline constexpr std::string_view kCounter4 = "counter 4";

// Every template here, the ones inside first.
inline constexpr std::array<std::string_view, 8> kNames = {kSrLatch, kDLatch, kDff, kTff, kRegister4, kRegister8, kShift8, kCounter4};

inline pixie::Entity GateAt(Rig& rig, PieceKind kind, int inputs, pxPoint at) {
    const pixie::Entity gate = codec::Gate(rig, kind, inputs);
    crossbar::MoveTo(rig.world, gate, at);
    return gate;
}

inline Pin OutputPin(pixie::Entity piece, int pin = 0) {
    return GeometryOf(piece)->outputs[static_cast<std::size_t>(pin)];
}

// A splitter at `at`, turned by `rotation` and mirrored when `mirror`: its channels run the ways the
// crossing needs.
inline pixie::Entity SplitterAt(Rig& rig, pxPoint at, double rotation, bool mirror = false) {
    const pixie::Entity splitter = CreatePiece(rig.world, PieceKind::Splitter, at);
    auto& transform = splitter.Get<pixie::Transform2D>();
    transform.rotation = rotation;
    transform.scale.x = mirror ? -1.0 : 1.0;
    rig.world.ResetInterpolation(splitter);
    return splitter;
}

inline pixie::Entity RelayAt(Rig& rig, pxPoint at, double rotation = 0.0) {
    const pixie::Entity relay = CreatePiece(rig.world, PieceKind::Relay, at);
    relay.Get<pixie::Transform2D>().rotation = rotation;
    rig.world.ResetInterpolation(relay);
    return relay;
}

inline pixie::Entity ChipAt(Rig& rig, std::string_view name, const std::filesystem::path& folder, pxPoint at) {
    const pixie::Entity chip = adder::Place(rig, name, folder, pxPoint(0.0, 0.0));
    if (chip) {
        crossbar::MoveTo(rig.world, chip, at);
    }
    return chip;
}

// R and S into two NORs: Q = NOR(R, nQ) on top, nQ = NOR(S, Q) below. Q runs right, down through a
// mirrored splitter (its second channel, top to bottom), and into the lower NOR's upper input; nQ runs
// right, up, and left through the splitter's first channel (mirrored: right to left) into the upper
// NOR's lower input.
inline bool BuildSrLatch(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity top = GateAt(rig, PieceKind::Nor, 2, pxPoint(0.0, -64.0));
    const pixie::Entity bottom = GateAt(rig, PieceKind::Nor, 2, pxPoint(0.0, 64.0));
    const Pin q = OutputPin(top);
    const Pin nq = OutputPin(bottom);
    const pixie::Entity r = adder::Port(rig, PieceKind::In, pxPoint(-224.0, crossbar::InputPin(top, 0).end.y), "R");
    const pixie::Entity s = adder::Port(rig, PieceKind::In, pxPoint(-224.0, crossbar::InputPin(bottom, 1).end.y), "S");
    const pixie::Entity outQ = adder::Port(rig, PieceKind::Out, pxPoint(256.0, q.end.y), "Q");
    const pixie::Entity outNq = adder::Port(rig, PieceKind::Out, pxPoint(256.0, nq.end.y), "nQ");
    adder::Wire(rig, r, 0, top, 0);
    adder::Wire(rig, s, 0, bottom, 1);
    adder::Wire(rig, top, 0, outQ, 0);
    adder::Wire(rig, bottom, 0, outNq, 0);
    const pixie::Entity cross = SplitterAt(rig, pxPoint(96.0, -16.0), 0.0, true);
    adder::Wire(rig, top, 0, cross, 1, {pxPoint(96.0, q.end.y)});
    adder::Wire(rig, cross, 1, bottom, 0, {pxPoint(96.0, 32.0), pxPoint(-96.0, 32.0), pxPoint(-96.0, crossbar::InputPin(bottom, 0).end.y)});
    adder::Wire(rig, bottom, 0, cross, 0, {pxPoint(160.0, nq.end.y), pxPoint(160.0, -16.0)});
    adder::Wire(rig, cross, 0, top, 1, {pxPoint(-128.0, -16.0), pxPoint(-128.0, crossbar::InputPin(top, 1).end.y)});
    return codec::Save(rig, kSrLatch, folder);
}

// D and E into R = AND(NOT D, E) on top and S = AND(D, E) below, and those into an "sr latch". D runs
// right along its row through the NOT; it also runs down and right, through a splitter (turned: its
// second channel left to right), to the lower AND; E runs right into the lower AND and up through the
// splitter's first channel (turned: bottom to top) into the upper AND.
inline bool BuildDLatch(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity andR = GateAt(rig, PieceKind::And, 2, pxPoint(0.0, -48.0));
    const pixie::Entity andS = GateAt(rig, PieceKind::And, 2, pxPoint(0.0, 64.0));
    const double dy = crossbar::InputPin(andR, 0).end.y;
    const double ey = crossbar::InputPin(andS, 1).end.y;
    const pixie::Entity notD = GateAt(rig, PieceKind::Not, 1, pxPoint(-224.0, dy));
    const pixie::Entity d = adder::Port(rig, PieceKind::In, pxPoint(-400.0, dy), "D");
    const pixie::Entity e = adder::Port(rig, PieceKind::In, pxPoint(-400.0, ey), "E");
    const pixie::Entity cross = SplitterAt(rig, pxPoint(-128.0, 0.0), -std::numbers::pi / 2.0);
    adder::Wire(rig, d, 0, notD, 0);
    adder::Wire(rig, notD, 0, andR, 0);
    adder::Wire(rig, d, 0, cross, 1, {pxPoint(-300.0, dy), pxPoint(-300.0, 0.0)});
    adder::Wire(rig, cross, 1, andS, 0, {pxPoint(-70.0, 0.0), pxPoint(-70.0, crossbar::InputPin(andS, 0).end.y)});
    adder::Wire(rig, e, 0, andS, 1);
    adder::Wire(rig, e, 0, cross, 0, {pxPoint(-128.0, ey)});
    adder::Wire(rig, cross, 0, andR, 1, {pxPoint(-128.0, crossbar::InputPin(andR, 1).end.y)});

    const pixie::Entity latch = adder::Place(rig, kSrLatch, folder, pxPoint(0.0, 0.0));
    if (!latch) {
        return false;
    }
    codec::Beside(rig, latch, 112.0, 16.0);
    crossbar::MoveTo(rig.world, latch, pxPoint(latch.Get<pixie::Transform2D>().position.x, 8.0));
    const int pinR = adder::PinOf(rig, latch, "R", true);
    const int pinS = adder::PinOf(rig, latch, "S", true);
    adder::Wire(rig, andR, 0, latch, pinR,
                {pxPoint(80.0, OutputPin(andR).end.y), pxPoint(80.0, crossbar::InputPin(latch, pinR).end.y)});
    adder::Wire(rig, andS, 0, latch, pinS,
                {pxPoint(96.0, OutputPin(andS).end.y), pxPoint(96.0, crossbar::InputPin(latch, pinS).end.y)});
    const PieceGeometry box = *GeometryOf(latch);
    for (const std::string_view name : {"Q", "nQ"}) {
        const int pin = adder::PinOf(rig, latch, name, false);
        const pxPoint end = box.outputs[static_cast<std::size_t>(pin)].end;
        adder::Wire(rig, latch, pin, adder::Port(rig, PieceKind::Out, pxPoint(end.x + 96.0, end.y), std::string(name)), 0);
    }
    return codec::Save(rig, kDLatch, folder);
}

// D, CLK, and CLR in; a plane makes D' = D·nCLR, Em = nCLK + CLR, and Es = CLK + CLR, whose rows run
// on into the master "d latch" (D', Em) and under it into the slave (the master's Q, Es).
inline bool BuildDff(const std::filesystem::path& folder) {
    Rig rig;
    enum { D, CLK, nCLK, CLR, nCLR };
    const codec::Plane plane = codec::BuildPlane(rig, folder, {"D", "CLK", "!CLK", "CLR", "!CLR"},
                                                 {{PieceKind::And, "", {D, nCLR}}, {PieceKind::Or, "", {nCLK, CLR}}, {PieceKind::Or, "", {CLK, CLR}}});
    if (plane.sinks.size() != 3) {
        return false;
    }
    // Left to right: Es, Em, D'; their rows the other way, D' the highest.
    const pixie::Entity es = plane.sinks[0];
    const pixie::Entity em = plane.sinks[1];
    const pixie::Entity dPrime = plane.sinks[2];
    const double rowD = plane.layout.rows[2][0];
    const double rowEm = plane.layout.rows[1][0];
    const double rowEs = plane.layout.rows[0][0];
    const double middle = (rowD + rowEm) * 0.5;

    const pixie::Entity master = adder::Place(rig, kDLatch, folder, pxPoint(0.0, 0.0));
    const pixie::Entity slave = adder::Place(rig, kDLatch, folder, pxPoint(0.0, 0.0));
    if (!master || !slave) {
        return false;
    }
    const double masterRight = codec::Beside(rig, master, plane.layout.portX, 0.0);
    crossbar::MoveTo(rig.world, master, pxPoint(master.Get<pixie::Transform2D>().position.x, middle));
    codec::Beside(rig, slave, masterRight, 160.0);
    crossbar::MoveTo(rig.world, slave, pxPoint(slave.Get<pixie::Transform2D>().position.x, middle));

    const auto into = [&](pixie::Entity from, double row, pixie::Entity chip, std::string_view label, double turn) {
        const int pin = adder::PinOf(rig, chip, label, true);
        const double x = OutputPin(from).end.x + kLead;
        adder::Wire(rig, from, 0, chip, pin,
                    {pxPoint(x, row), pxPoint(turn, row), pxPoint(turn, crossbar::InputPin(chip, pin).end.y)});
    };
    const double masterLeft = crossbar::InputsLeft(master);
    const double slaveLeft = crossbar::InputsLeft(slave);
    into(dPrime, rowD, master, "D", masterLeft - 40.0);
    into(em, rowEm, master, "E", masterLeft - 24.0);
    into(es, rowEs, slave, "E", slaveLeft - 24.0);
    adder::Wire(rig, master, adder::PinOf(rig, master, "Q", false), slave, adder::PinOf(rig, slave, "D", true));
    const PieceGeometry box = *GeometryOf(slave);
    for (const std::string_view name : {"Q", "nQ"}) {
        const int pin = adder::PinOf(rig, slave, name, false);
        const pxPoint end = box.outputs[static_cast<std::size_t>(pin)].end;
        adder::Wire(rig, slave, pin, adder::Port(rig, PieceKind::Out, pxPoint(end.x + 96.0, end.y), std::string(name)), 0);
    }
    return codec::Save(rig, kDff, folder);
}

// T xor Q into a "dff"'s D: Q runs right, over the top, and down into the XOR. CLK and CLR run under
// the XOR into the dff.
inline bool BuildTff(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity dff = ChipAt(rig, kDff, folder, pxPoint(0.0, 0.0));
    if (!dff) {
        return false;
    }
    const Pin d = crossbar::InputPin(dff, adder::PinOf(rig, dff, "D", true));
    const Pin clk = crossbar::InputPin(dff, adder::PinOf(rig, dff, "CLK", true));
    const Pin clr = crossbar::InputPin(dff, adder::PinOf(rig, dff, "CLR", true));
    const pixie::Entity flip = GateAt(rig, PieceKind::Xor, 2, pxPoint(0.0, d.end.y));
    crossbar::MoveTo(rig.world, flip, pxPoint(d.end.x - 48.0 - (OutputPin(flip).end.x - flip.Get<pixie::Transform2D>().position.x), d.end.y));
    adder::Wire(rig, flip, 0, dff, adder::PinOf(rig, dff, "D", true));
    const Pin feedback = crossbar::InputPin(flip, 0);
    const Pin toggle = crossbar::InputPin(flip, 1);
    const double down = crossbar::InputsLeft(flip) - 24.0;
    const pixie::Entity t = adder::Port(rig, PieceKind::In, pxPoint(down - 40.0 - 26.0, toggle.end.y), "T");
    adder::Wire(rig, t, 0, flip, 1);
    const pixie::Entity inClk = adder::Port(rig, PieceKind::In, pxPoint(down - 200.0, clk.end.y), "CLK");
    const pixie::Entity inClr = adder::Port(rig, PieceKind::In, pxPoint(down - 200.0, clr.end.y), "CLR");
    adder::Wire(rig, inClk, 0, dff, adder::PinOf(rig, dff, "CLK", true));
    adder::Wire(rig, inClr, 0, dff, adder::PinOf(rig, dff, "CLR", true));
    const int q = adder::PinOf(rig, dff, "Q", false);
    const double top = GeometryOf(dff)->body[0].y - 40.0;
    adder::Wire(rig, dff, q, flip, 0,
                {pxPoint(OutputPin(dff, q).end.x + kLead, top), pxPoint(down, top), pxPoint(down, feedback.end.y)});
    for (const std::string_view name : {"Q", "nQ"}) {
        const int pin = adder::PinOf(rig, dff, name, false);
        const pxPoint end = OutputPin(dff, pin).end;
        adder::Wire(rig, dff, pin, adder::Port(rig, PieceKind::Out, pxPoint(end.x + 128.0, end.y), std::string(name)), 0);
    }
    return codec::Save(rig, kTff, folder);
}

// D0.. into a "dff" each, CLK and CLR into every one, through the crossbar; Q0.. out.
inline bool BuildRegister(const std::filesystem::path& folder, int bits, std::string_view name) {
    Rig rig;
    std::vector<std::string> inputs;
    for (int i = 0; i < bits; ++i) {
        inputs.push_back(std::format("D{}", i));
    }
    inputs.push_back("CLK");
    inputs.push_back("CLR");
    std::vector<codec::Sink> sinks;
    for (int i = 0; i < bits; ++i) {
        sinks.push_back({PieceKind::Chip, std::format("Q{}", i), {i, bits, bits + 1}, kDff});
    }
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, sinks);
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

// Pieces in a row along X, `gap` between one's right end and the next one's left end, on the height 0.
// Returns them, or nothing when a template is missing.
inline std::vector<pixie::Entity> ChipRow(Rig& rig, std::string_view name, const std::filesystem::path& folder, int count, double gap) {
    std::vector<pixie::Entity> chips;
    double x = 0.0;
    for (int i = 0; i < count; ++i) {
        const pixie::Entity chip = adder::Place(rig, name, folder, pxPoint(0.0, 0.0));
        if (!chip) {
            return {};
        }
        x = codec::Beside(rig, chip, x, i == 0 ? 0.0 : gap);
        chips.push_back(chip);
    }
    return chips;
}

// Where a row of chips' buses run, under them, and how far apart chips stand.
inline constexpr double kClockBus = 96.0;
inline constexpr double kClearBus = 160.0;
inline constexpr double kOutRow = -96.0;
inline constexpr double kChipGap = 176.0;

// Each chip's Q0.. out to an Out port above and right of it, labelled Q<i>.
inline void QsUp(Rig& rig, const std::vector<pixie::Entity>& chips) {
    for (std::size_t i = 0; i < chips.size(); ++i) {
        const int q = adder::PinOf(rig, chips[i], "Q", false);
        const Pin out = OutputPin(chips[i], q);
        const pixie::Entity port = adder::Port(rig, PieceKind::Out, pxPoint(out.end.x + 100.0, kOutRow), std::format("Q{}", i));
        adder::Wire(rig, chips[i], q, port, 0, {pxPoint(out.end.x + kLead + 8.0, kOutRow)});
    }
}

// CLR from the left along kClearBus, a relay under each chip's CLR, up into it: through `crossings`'
// first channel when one stands there (a splitter turned to carry it up), else straight.
inline void ClearBus(Rig& rig, const std::vector<pixie::Entity>& chips, const std::vector<pixie::Entity>& crossings, int crossingPin) {
    const double firstUp = crossbar::InputsLeft(chips.front()) - 24.0;
    const pixie::Entity clr = adder::Port(rig, PieceKind::In, pxPoint(firstUp - 200.0, kClearBus), "CLR");
    pixie::Entity previous = clr;
    for (std::size_t i = 0; i < chips.size(); ++i) {
        const double up = crossbar::InputsLeft(chips[i]) - 24.0;
        const pixie::Entity relay = RelayAt(rig, pxPoint(up - kRelayRadius - kStub - kLead, kClearBus));
        adder::Wire(rig, previous, 0, relay, 0);
        const int pin = adder::PinOf(rig, chips[i], "CLR", true);
        const double y = crossbar::InputPin(chips[i], pin).end.y;
        if (i < crossings.size()) {
            adder::Wire(rig, relay, 0, crossings[i], crossingPin);
            adder::Wire(rig, crossings[i], crossingPin, chips[i], pin, {pxPoint(up, y)});
        } else {
            adder::Wire(rig, relay, 0, chips[i], pin, {pxPoint(up, y)});
        }
        previous = relay;
    }
}

// SI into the first "dff"'s D, each one's Q into the next one's D. CLK comes in from the right along
// kClockBus, right to left: a splitter (turned half round: right to left, and bottom to top) where
// each chip's CLR comes up across it, then a relay whose output runs up into that chip's CLK and on
// left; CLR runs from the left along kClearBus.
inline bool BuildShift(const std::filesystem::path& folder, int bits, std::string_view name) {
    Rig rig;
    const std::vector<pixie::Entity> chips = ChipRow(rig, kDff, folder, bits, kChipGap);
    if (chips.empty()) {
        return false;
    }
    const pixie::Entity si = adder::Port(rig, PieceKind::In, pxPoint(crossbar::InputsLeft(chips[0]) - 120.0, crossbar::InputPin(chips[0], 0).end.y), "SI");
    adder::Wire(rig, si, 0, chips[0], adder::PinOf(rig, chips[0], "D", true));
    for (std::size_t i = 1; i < chips.size(); ++i) {
        const int q = adder::PinOf(rig, chips[i - 1], "Q", false);
        const int d = adder::PinOf(rig, chips[i], "D", true);
        const Pin out = OutputPin(chips[i - 1], q);
        const double turn = out.end.x + 32.0;
        adder::Wire(rig, chips[i - 1], q, chips[i], d, {pxPoint(turn, out.end.y), pxPoint(turn, crossbar::InputPin(chips[i], d).end.y)});
    }
    QsUp(rig, chips);

    std::vector<pixie::Entity> crossings(chips.size());
    std::vector<pixie::Entity> relays(chips.size());
    for (std::size_t i = 0; i < chips.size(); ++i) {
        const double left = crossbar::InputsLeft(chips[i]);
        const double up = left - 24.0;
        crossings[i] = SplitterAt(rig, pxPoint(up, kClockBus), std::numbers::pi);
        // Its output's lead ends where the clock goes up, 112 left of the crossing.
        const double clockUp = up - 112.0;
        relays[i] = RelayAt(rig, pxPoint(clockUp + kRelayRadius + kStub + kLead, kClockBus), std::numbers::pi);
        const int pin = adder::PinOf(rig, chips[i], "CLK", true);
        adder::Wire(rig, crossings[i], 0, relays[i], 0);
        adder::Wire(rig, relays[i], 0, chips[i], pin, {pxPoint(clockUp, crossbar::InputPin(chips[i], pin).end.y)});
    }
    // CLK, at the right end, mirrored so its output faces left, into the last crossing; each relay on
    // into the crossing before it.
    const Pin lastOut = OutputPin(chips.back(), 0);
    const pixie::Entity clk = adder::Port(rig, PieceKind::In, pxPoint(lastOut.end.x + 120.0, kClockBus), "CLK");
    clk.Get<pixie::Transform2D>().scale.x = -1.0;
    rig.world.ResetInterpolation(clk);
    adder::Wire(rig, clk, 0, crossings.back(), 0);
    for (std::size_t i = chips.size() - 1; i > 0; --i) {
        adder::Wire(rig, relays[i], 0, crossings[i - 1], 0);
    }
    ClearBus(rig, chips, crossings, 1);
    return codec::Save(rig, name, folder);
}

// A ripple of "t flip-flop"s: each one's T held at 1 by a NOT with nothing in it above it; CLK into
// the first one's CLK, each one's nQ into the next one's CLK; CLR from the left along kClearBus.
inline bool BuildCounter(const std::filesystem::path& folder, int bits, std::string_view name) {
    Rig rig;
    const std::vector<pixie::Entity> chips = ChipRow(rig, kTff, folder, bits, kChipGap);
    if (chips.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < chips.size(); ++i) {
        const double left = crossbar::InputsLeft(chips[i]);
        const int t = adder::PinOf(rig, chips[i], "T", true);
        const pixie::Entity one = GateAt(rig, PieceKind::Not, 1, pxPoint(left - 80.0, -60.0));
        adder::Wire(rig, one, 0, chips[i], t, {pxPoint(left - 30.0, crossbar::InputPin(chips[i], t).end.y)});
        const int clkPin = adder::PinOf(rig, chips[i], "CLK", true);
        if (i == 0) {
            const pixie::Entity clk = adder::Port(rig, PieceKind::In, pxPoint(left - 140.0, crossbar::InputPin(chips[i], clkPin).end.y), "CLK");
            adder::Wire(rig, clk, 0, chips[i], clkPin);
        } else {
            const int nq = adder::PinOf(rig, chips[i - 1], "nQ", false);
            const Pin out = OutputPin(chips[i - 1], nq);
            const double turn = out.end.x + 64.0;
            adder::Wire(rig, chips[i - 1], nq, chips[i], clkPin,
                        {pxPoint(turn, out.end.y), pxPoint(turn, crossbar::InputPin(chips[i], clkPin).end.y)});
        }
    }
    QsUp(rig, chips);
    ClearBus(rig, chips, {}, 0);
    return codec::Save(rig, name, folder);
}

inline bool BuildEvery(const std::filesystem::path& folder) {
    return BuildSrLatch(folder) && BuildDLatch(folder) && BuildDff(folder) && BuildTff(folder) && BuildRegister(folder, 4, kRegister4) &&
           BuildRegister(folder, 8, kRegister8) && BuildShift(folder, 8, kShift8) && BuildCounter(folder, 4, kCounter4);
}

// The demo: a dff with a switch on D and buttons on CLK and CLR, and its Q on a light; under it, a
// counter 4 with buttons on CLK and CLR, its bits on four lights and on into a probe.
struct Demo {
    pixie::Entity dff;
    pixie::Entity d;
    pixie::Entity clock;
    pixie::Entity clear;
    pixie::Entity q;
    pixie::Entity counter;
    pixie::Entity count;
    pixie::Entity reset;
    std::vector<pixie::Entity> bits;
    pixie::Entity probe;
};

inline Demo BuildDemo(Rig& rig, const std::filesystem::path& folder) {
    Demo demo;
    demo.dff = ChipAt(rig, kDff, folder, pxPoint(0.0, -240.0));
    demo.counter = ChipAt(rig, kCounter4, folder, pxPoint(0.0, 160.0));
    if (!demo.dff || !demo.counter) {
        return demo;
    }
    const double dffLeft = crossbar::InputsLeft(demo.dff);
    const auto pinY = [&](pixie::Entity chip, std::string_view label) {
        return crossbar::InputPin(chip, adder::PinOf(rig, chip, label, true)).end.y;
    };
    // Boxes 24 apart overlap: the switch and the buttons stand at three distances.
    demo.d = adder::Port(rig, PieceKind::In, pxPoint(dffLeft - 288.0, pinY(demo.dff, "D")), "D");
    demo.clock = CreatePiece(rig.world, PieceKind::Button, pxPoint(dffLeft - 192.0, pinY(demo.dff, "CLK")));
    demo.clear = CreatePiece(rig.world, PieceKind::Button, pxPoint(dffLeft - 96.0, pinY(demo.dff, "CLR")));
    demo.clock.Get<Piece>().label = "CLK";
    demo.clear.Get<Piece>().label = "CLR";
    adder::Wire(rig, demo.d, 0, demo.dff, adder::PinOf(rig, demo.dff, "D", true));
    adder::Wire(rig, demo.clock, 0, demo.dff, adder::PinOf(rig, demo.dff, "CLK", true));
    adder::Wire(rig, demo.clear, 0, demo.dff, adder::PinOf(rig, demo.dff, "CLR", true));
    const int q = adder::PinOf(rig, demo.dff, "Q", false);
    const Pin qOut = OutputPin(demo.dff, q);
    demo.q = adder::Port(rig, PieceKind::Out, pxPoint(qOut.end.x + 128.0, qOut.end.y), "Q");
    adder::Wire(rig, demo.dff, q, demo.q, 0);

    const double counterLeft = crossbar::InputsLeft(demo.counter);
    demo.count = CreatePiece(rig.world, PieceKind::Button, pxPoint(counterLeft - 160.0, pinY(demo.counter, "CLK")));
    demo.reset = CreatePiece(rig.world, PieceKind::Button, pxPoint(counterLeft - 64.0, pinY(demo.counter, "CLR")));
    demo.count.Get<Piece>().label = "CLK";
    demo.reset.Get<Piece>().label = "CLR";
    adder::Wire(rig, demo.count, 0, demo.counter, adder::PinOf(rig, demo.counter, "CLK", true));
    adder::Wire(rig, demo.reset, 0, demo.counter, adder::PinOf(rig, demo.counter, "CLR", true));
    const PieceGeometry box = *GeometryOf(demo.counter);
    demo.probe = CreatePiece(rig.world, PieceKind::Probe, pxPoint(0.0, 0.0));
    const double lights = box.outputs[0].end.x + 96.0;
    for (int bit = 0; bit < 4; ++bit) {
        const int pin = adder::PinOf(rig, demo.counter, std::format("Q{}", bit), false);
        const pxPoint end = box.outputs[static_cast<std::size_t>(pin)].end;
        demo.bits.push_back(adder::Port(rig, PieceKind::Out, pxPoint(lights, end.y), std::format("Q{}", bit)));
        adder::Wire(rig, demo.counter, pin, demo.bits.back(), 0);
    }
    codec::Beside(rig, demo.probe, lights + 16.0, 96.0);
    crossbar::MoveTo(rig.world, demo.probe, pxPoint(demo.probe.Get<pixie::Transform2D>().position.x, 160.0));
    for (int bit = 0; bit < 4; ++bit) {
        adder::Wire(rig, demo.bits[static_cast<std::size_t>(bit)], 0, demo.probe, bit);
    }
    return demo;
}

} // namespace memory
