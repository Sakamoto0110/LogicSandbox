#pragma once

// The calculator: two numbers typed on the pinpad, each kept in a slot when OK is pressed, shown in
// decimal on 9-digit displays and in binary on lights A0..A31 and B0..B31, where the panel reads them;
// Compute adds them, or subtracts B from A while the switch SUB is on, and the result shows on lights
// S0..S31 (its size) and NEG (below 0), and in decimal on an 11-digit display, the leftmost digit a
// minus sign. Laid out along X:
//
// 1. the pinpad, K through an AND that refuses a tenth digit (FULL: digit 8 is no longer 0), the
//    encoder, and a pack of 8: B0..B3, K', CLR (with AC, through an OR), OK, and AC (a button that
//    clears everything);
// 2. "digits 9" above and the accumulator below, each fed by an unpack of that bus; a pack of 36 (the
//    digits) and a pack of 35 (the 32 bits, then LOAD A, LOAD B, and CLR from "control");
// 3. the number being typed, decoded onto a 9-digit display, from the digits' bus;
// 4. slot A, fed by the digits' bus from above and the bits' bus from below; its digits decoded onto a
//    display above the lines it passes on, its bits on lights;
// 5. slot B, fed by what slot A passes on, its digits and its bits likewise; A's bits run on under it;
// 6. "add or subtract 32" (B from above, A from below, SUB from a switch under it), "result
//    register" (clocked by the compute button's fall, cleared by CLR as slot B passes it on),
//    "magnitude 32", its bits on lights S0..S31 and NEG, "binary to bcd 32", "bcd 10 to 7 segment",
//    and the display, each one's outputs straight into the next one's inputs; NEG runs under them to
//    the minus sign.
//
// "control" (OK and AC in, LOADA, LOADB, and CLR out): a "t flip-flop" that turns over when OK falls,
// so OKs go to A, B, A, ...; LOADA is OK while it is 0, LOADB while it is 1; AC clears it, and the
// slots. Every set of bits that goes two places goes on a bus.

#include "Result.hpp"

#include <algorithm>
#include <format>
#include <numbers>
#include <tuple>
#include <vector>

namespace calculator {

inline constexpr std::string_view kControl = "control";

// OK and AC in; LOADA, LOADB, and CLR out. OK goes through a NOT into the flip-flop's CLK and, over the
// top, into two NORs: LOADA = NOR(nOK, Q), LOADB = NOR(nOK, nQ). LOADA crosses nOK's way down to the
// second NOR through a splitter. AC clears the flip-flop and comes out as CLR.
inline bool BuildControl(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity ok = adder::Port(rig, PieceKind::In, pxPoint(0.0, 0.0), "OK");
    const pixie::Entity ac = adder::Port(rig, PieceKind::In, pxPoint(0.0, 640.0), "AC");
    const pixie::Entity notOk = memory::GateAt(rig, PieceKind::Not, 1, pxPoint(208.0, 200.0));
    const pixie::Entity one = memory::GateAt(rig, PieceKind::Not, 1, pxPoint(336.0, 96.0));
    const pixie::Entity flip = adder::Place(rig, memory::kTff, folder, pxPoint(0.0, 0.0));
    if (!flip) {
        return false;
    }
    codec::Beside(rig, flip, 420.0, 0.0);
    AlignInput(rig, flip, adder::PinOf(rig, flip, "CLK", true), 200.0);
    const int t = adder::PinOf(rig, flip, "T", true);
    const int clk = adder::PinOf(rig, flip, "CLK", true);
    const int clr = adder::PinOf(rig, flip, "CLR", true);
    const int q = adder::PinOf(rig, flip, "Q", false);
    const int nq = adder::PinOf(rig, flip, "nQ", false);
    const double right = GeometryOf(flip)->outputs[0].end.x;

    adder::Wire(rig, ok, 0, notOk, 0, {pxPoint(100.0, 0.0), pxPoint(100.0, 200.0)});
    adder::Wire(rig, notOk, 0, flip, clk);
    adder::Wire(rig, one, 0, flip, t, {pxPoint(392.0, 96.0), pxPoint(392.0, crossbar::InputPin(flip, t).end.y)});
    adder::Wire(rig, ac, 0, flip, clr, {pxPoint(80.0, 640.0), pxPoint(80.0, crossbar::InputPin(flip, clr).end.y)});

    const pixie::Entity norA = memory::GateAt(rig, PieceKind::Nor, 2, pxPoint(right + 160.0, 120.0));
    const pixie::Entity norB = memory::GateAt(rig, PieceKind::Nor, 2, pxPoint(right + 400.0, 320.0));
    // Q up into NOR A's lower input; nQ down into NOR B's lower input.
    adder::Wire(rig, flip, q, norA, 1, {pxPoint(right + 40.0, memory::OutputPin(flip, q).end.y), pxPoint(right + 40.0, crossbar::InputPin(norA, 1).end.y)});
    adder::Wire(rig, flip, nq, norB, 1, {pxPoint(right + 56.0, memory::OutputPin(flip, nq).end.y), pxPoint(right + 56.0, crossbar::InputPin(norB, 1).end.y)});
    // nOK over the top into both NORs' upper inputs.
    const double overNorA = crossbar::InputsLeft(norA) - 24.0;
    const double overNorB = crossbar::InputsLeft(norB) - 40.0;
    adder::Wire(rig, notOk, 0, norA, 0, {pxPoint(264.0, 200.0), pxPoint(264.0, 32.0), pxPoint(overNorA, 32.0), pxPoint(overNorA, crossbar::InputPin(norA, 0).end.y)});
    const double laneA = memory::OutputPin(norA, 0).end.y;
    const pixie::Entity cross = memory::SplitterAt(rig, pxPoint(overNorB, laneA), 0.0);
    adder::Wire(rig, notOk, 0, cross, 1, {pxPoint(264.0, 200.0), pxPoint(264.0, 32.0), pxPoint(overNorB, 32.0)});
    adder::Wire(rig, cross, 1, norB, 0, {pxPoint(overNorB, crossbar::InputPin(norB, 0).end.y)});
    adder::Wire(rig, norA, 0, cross, 0);

    const double outX = GeometryOf(norB)->outputs[0].end.x + 160.0;
    const pixie::Entity loadA = adder::Port(rig, PieceKind::Out, pxPoint(outX, laneA), "LOADA");
    const pixie::Entity loadB = adder::Port(rig, PieceKind::Out, pxPoint(outX, memory::OutputPin(norB, 0).end.y), "LOADB");
    const pixie::Entity cleared = adder::Port(rig, PieceKind::Out, pxPoint(outX, 640.0), "CLR");
    adder::Wire(rig, cross, 0, loadA, 0);
    adder::Wire(rig, norB, 0, loadB, 0);
    adder::Wire(rig, ac, 0, cleared, 0);
    return codec::Save(rig, kControl, folder);
}

// The whole calculator, as above.
struct Calculator {
    pixie::Entity pinpad;
    pixie::Entity ac;
    pixie::Entity entry;
    pixie::Entity displayA;
    pixie::Entity displayB;
    std::vector<pixie::Entity> lightsA;
    std::vector<pixie::Entity> lightsB;
    pixie::Entity compute;
    pixie::Entity sub;
    std::vector<pixie::Entity> lightsS;
    pixie::Entity negative;
    pixie::Entity result;
    bool built = false;
};

inline pixie::Entity BusEnd(Rig& rig, PieceKind kind, int lanes) {
    const pixie::Entity piece = CreatePiece(rig.world, kind, pxPoint(0.0, 0.0));
    piece.Get<Piece>().inputs = lanes;
    return piece;
}

// `device`: built to be a device (BuildCalculatorDevice): its lights are relays, which carry its bits
// on inside it and are no pins, and SUB is a power source, a switch on its face.
inline Calculator BuildCalculator(Rig& rig, const std::filesystem::path& folder, bool device = false) {
    Calculator calc;
    // A light a slot's or the magnitude's bits come out on: an Out port, or in a device a relay.
    const auto light = [&](pxPoint at, std::string label) {
        if (!device) {
            return adder::Port(rig, PieceKind::Out, at, std::move(label));
        }
        const pixie::Entity relay = CreatePiece(rig.world, PieceKind::Relay, at);
        relay.Get<Piece>().label = std::move(label);
        return relay;
    };
    const auto place = [&](std::string_view name) { return adder::Place(rig, name, folder, pxPoint(0.0, 0.0)); };

    // 1. The pinpad, K's gate, the encoder, and the pack of 8: B0..B3, K', CLR, OK, AC.
    calc.pinpad = CreatePiece(rig.world, PieceKind::Pinpad, pxPoint(0.0, 0.0));
    const pixie::Entity encoder = place(codec::kEncoder);
    const pixie::Entity pack8 = BusEnd(rig, PieceKind::Pack, 8);
    const pixie::Entity gate = memory::GateAt(rig, PieceKind::And, 2, pxPoint(0.0, 0.0));
    if (!encoder) {
        return calc;
    }
    codec::Beside(rig, calc.pinpad, -12000.0, 0.0);
    const double padOut = GeometryOf(calc.pinpad)->outputs[0].end.x;
    const double nfX = padOut + 112.0;
    codec::Beside(rig, gate, nfX + 40.0, 0.0);
    double x = codec::Beside(rig, encoder, GeometryOf(gate)->outputs[0].end.x, 240.0);
    codec::Beside(rig, pack8, x, 400.0);
    AlignOutput(rig, encoder, 0, crossbar::InputPin(pack8, 0).end.y);
    AlignOutput(rig, calc.pinpad, 0, crossbar::InputPin(encoder, 0).end.y);
    for (int d = 0; d <= 9; ++d) {
        adder::Wire(rig, calc.pinpad, d, encoder, d);
    }
    for (int bit = 0; bit < 4; ++bit) {
        adder::Wire(rig, encoder, bit, pack8, bit);
    }
    const double kY = memory::OutputPin(calc.pinpad, kPinpadK).end.y;
    AlignInput(rig, gate, 0, kY);
    adder::Wire(rig, calc.pinpad, kPinpadK, gate, 0);
    // Under the encoder: rows for K', CLR, OK, and AC, 80 apart.
    const double encoderBottom = GeometryOf(encoder)->body[2].y;
    const double rowK = std::max(encoderBottom, GeometryOf(gate)->body[2].y) + 48.0;
    const double rowClr = rowK + 80.0;
    const double rowOk = rowK + 160.0;
    const double rowAc = rowK + 240.0;
    // CLR and OK drop to their rows (OK, the lower, first and deeper), through splitters where NOT FULL
    // comes up across them.
    const pixie::Entity crossClr = memory::SplitterAt(rig, pxPoint(nfX, rowClr), -std::numbers::pi / 2.0);
    const pixie::Entity crossOk = memory::SplitterAt(rig, pxPoint(nfX, rowOk), -std::numbers::pi / 2.0);
    adder::Wire(rig, calc.pinpad, kPinpadOkOut, crossOk, 1, {pxPoint(padOut + 32.0, memory::OutputPin(calc.pinpad, kPinpadOkOut).end.y), pxPoint(padOut + 32.0, rowOk)});
    adder::Wire(rig, calc.pinpad, kPinpadClr, crossClr, 1, {pxPoint(padOut + 64.0, memory::OutputPin(calc.pinpad, kPinpadClr).end.y), pxPoint(padOut + 64.0, rowClr)});
    adder::Wire(rig, crossOk, 0, crossClr, 0);
    adder::Wire(rig, crossClr, 0, gate, 1, {pxPoint(nfX, crossbar::InputPin(gate, 1).end.y)});
    calc.ac = CreatePiece(rig.world, PieceKind::Button, pxPoint(nfX + 160.0, rowAc));
    calc.ac.Get<Piece>().label = "AC";
    // Into the pack from their rows, the upper pin's line turning up first.
    const double packLeft = crossbar::InputsLeft(pack8);
    const auto rise = [&](pixie::Entity from, int pin, double row, int toPin, double turn) {
        const Pin out = memory::OutputPin(from, pin);
        std::vector<pxPoint> bends;
        if (std::abs(out.end.y - row) > 1e-6) {
            bends.push_back(pxPoint(out.end.x + kLead + 16.0, out.end.y));
            bends.push_back(pxPoint(out.end.x + kLead + 16.0, row));
        }
        bends.push_back(pxPoint(turn, row));
        bends.push_back(pxPoint(turn, crossbar::InputPin(pack8, toPin).end.y));
        adder::Wire(rig, from, pin, pack8, toPin, bends);
    };
    rise(gate, 0, rowK, 4, packLeft - 80.0);
    // AC clears the number being typed too: CLR goes through an OR with AC, which comes up to it from
    // its row through a splitter on OK's.
    const double acUp = packLeft - 480.0;
    const pixie::Entity clear = memory::GateAt(rig, PieceKind::Or, 2, pxPoint(acUp + 120.0, rowClr));
    AlignInput(rig, clear, 0, rowClr);
    const pixie::Entity crossAc = memory::SplitterAt(rig, pxPoint(acUp, rowOk), -std::numbers::pi / 2.0);
    adder::Wire(rig, crossClr, 1, clear, 0);
    adder::Wire(rig, crossOk, 1, crossAc, 1);
    adder::Wire(rig, calc.ac, 0, crossAc, 0, {pxPoint(acUp, rowAc)});
    adder::Wire(rig, crossAc, 0, clear, 1, {pxPoint(acUp, crossbar::InputPin(clear, 1).end.y)});
    rise(clear, 0, rowClr, 5, packLeft - 64.0);
    rise(crossAc, 1, rowOk, 6, packLeft - 48.0);
    rise(calc.ac, 0, rowAc, 7, packLeft - 32.0);

    // FULL: digit 8's four bits (B<b>D8, every ninth lane of the digits' bus) into an OR4, through a
    // NOT, up through the splitters into the gate. Its unpack is fed from the digits' bus over the top.
    const pixie::Entity fullBus = BusEnd(rig, PieceKind::Unpack, 36);
    const pixie::Entity any = memory::GateAt(rig, PieceKind::Or, 4, pxPoint(0.0, 0.0));
    const pixie::Entity notFull = memory::GateAt(rig, PieceKind::Not, 1, pxPoint(0.0, 0.0));
    const double fullTop = std::max(rowAc + 160.0, GeometryOf(calc.pinpad)->body[2].y + 80.0);
    crossbar::MoveTo(rig.world, fullBus, pxPoint(nfX - 640.0, fullTop + 460.0));
    crossbar::MoveTo(rig.world, any, pxPoint(nfX - 360.0, fullTop + 460.0));
    crossbar::MoveTo(rig.world, notFull, pxPoint(nfX - 200.0, fullTop + 460.0));
    Bundle(rig, {{fullBus, 8, any, 0}, {fullBus, 17, any, 1}, {fullBus, 26, any, 2}, {fullBus, 35, any, 3}},
           crossbar::InputsLeft(any) - kLead - 8.0);
    adder::Wire(rig, any, 0, notFull, 0);
    adder::Wire(rig, notFull, 0, crossOk, 0, {pxPoint(nfX, memory::OutputPin(notFull, 0).end.y)});

    // 2. "digits 9" above, the accumulator below, each fed by an unpack of the 8.
    const double rowD = -2800.0;
    const double rowA = 2800.0;
    const pixie::Entity inD = BusEnd(rig, PieceKind::Unpack, 8);
    const pixie::Entity inA = BusEnd(rig, PieceKind::Unpack, 8);
    const pixie::Entity digits = place(kDigits9);
    const pixie::Entity accumulator = place(kAccumulator);
    const pixie::Entity pack36 = BusEnd(rig, PieceKind::Pack, 36);
    const pixie::Entity pack35 = BusEnd(rig, PieceKind::Pack, 35);
    const pixie::Entity control = place(kControl);
    if (!digits || !accumulator || !control) {
        return calc;
    }
    const double band2 = GeometryOf(pack8)->outputs[0].end.x + 480.0;
    for (const auto& [unpack, chip, pack, row] : {std::tuple{inD, digits, pack36, rowD}, std::tuple{inA, accumulator, pack35, rowA}}) {
        double at = codec::Beside(rig, unpack, band2, 0.0);
        at = codec::Beside(rig, chip, at, 200.0);
        codec::Beside(rig, pack, at, 200.0);
        crossbar::MoveTo(rig.world, chip, pxPoint(chip.Get<pixie::Transform2D>().position.x, row));
        AlignOutput(rig, unpack, 0, crossbar::InputPin(chip, 0).end.y);
        AlignInput(rig, pack, 0, memory::OutputPin(chip, 0).end.y);
        for (int i = 0; i < 6; ++i) {
            adder::Wire(rig, unpack, i, chip, i);
        }
        const int outputs = static_cast<int>(GeometryOf(chip)->outputs.size());
        for (int i = 0; i < outputs; ++i) {
            adder::Wire(rig, chip, i, pack, i);
        }
        const Pin bus = memory::OutputPin(pack8, 0);
        adder::Wire(rig, pack8, 0, unpack, 0, {pxPoint(bus.end.x + 48.0, crossbar::InputPin(unpack, 0).end.y)});
    }
    // OK and AC from the accumulator's unpack, down under it, into "control"; its three outputs up into
    // the pack's last pins.
    const double underA = std::max(GeometryOf(accumulator)->body[2].y, GeometryOf(pack35)->body[2].y) + 64.0;
    codec::Beside(rig, control, GeometryOf(accumulator)->body[0].x, 0.0);
    crossbar::MoveTo(rig.world, control, pxPoint(control.Get<pixie::Transform2D>().position.x, underA + 320.0));
    const Pin okOut = memory::OutputPin(inA, 6);
    const Pin acOut = memory::OutputPin(inA, 7);
    const double controlLeft = crossbar::InputsLeft(control);
    adder::Wire(rig, inA, 7, control, 1, {pxPoint(acOut.end.x + 24.0, acOut.end.y), pxPoint(acOut.end.x + 24.0, underA + 48.0),
                                          pxPoint(controlLeft - 32.0, underA + 48.0), pxPoint(controlLeft - 32.0, crossbar::InputPin(control, 1).end.y)});
    adder::Wire(rig, inA, 6, control, 0, {pxPoint(okOut.end.x + 40.0, okOut.end.y), pxPoint(okOut.end.x + 40.0, underA),
                                          pxPoint(controlLeft - 16.0, underA), pxPoint(controlLeft - 16.0, crossbar::InputPin(control, 0).end.y)});
    Bundle(rig, {{control, 0, pack35, 32}, {control, 1, pack35, 33}, {control, 2, pack35, 34}}, crossbar::InputsLeft(pack35) - kLead - 8.0);

    // What the pieces at the top cover so far: those whose bodies lie wholly below `below`.
    struct Box {
        double left = 0.0;
        double top = 0.0;
        double right = 0.0;
        double bottom = 0.0;
    };
    const auto extent = [&](double below) {
        Box box;
        bool any = false;
        rig.world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity e, const Piece&, const pixie::Transform2D&) {
            if (e.Has<Inside>()) {
                return;
            }
            const PieceGeometry geometry = *GeometryOf(e);
            double highest = 1e300;
            for (const pxPoint corner : geometry.body) {
                highest = std::min(highest, corner.y);
            }
            if (highest < below) {
                return;
            }
            for (const pxPoint corner : geometry.body) {
                box.left = any ? std::min(box.left, corner.x) : corner.x;
                box.right = any ? std::max(box.right, corner.x) : corner.x;
                box.top = any ? std::min(box.top, corner.y) : corner.y;
                box.bottom = any ? std::max(box.bottom, corner.y) : corner.y;
                any = true;
            }
        });
        return box;
    };
    // The digits' bus to FULL runs over the top.
    const double busTop = extent(-1e300).top - 400.0;
    const Pin digitsBus = memory::OutputPin(pack36, 0);
    const Pin bitsBus = memory::OutputPin(pack35, 0);
    const double digitsUp = digitsBus.end.x + 48.0;
    const double fullDown = std::min(GeometryOf(calc.pinpad)->body[0].x, crossbar::InputsLeft(fullBus)) - 200.0;
    const double bitsDown = bitsBus.end.x + 48.0;
    adder::Wire(rig, pack36, 0, fullBus, 0,
                {pxPoint(digitsUp, digitsBus.end.y), pxPoint(digitsUp, busTop - 80.0), pxPoint(fullDown, busTop - 80.0),
                 pxPoint(fullDown, crossbar::InputPin(fullBus, 0).end.y)});

    // 3. The number being typed: an unpack of the digits, decoded onto a display. A slot's decoder stands
    // with its bottom above `floor`, its lines up from the slot staircased (Bundle).
    const auto showDigits = [&](pixie::Entity from, double left, double floor) {
        const pixie::Entity bcd = place(kBcd9);
        const pixie::Entity display = CreatePiece(rig.world, PieceKind::Display8, pxPoint(0.0, 0.0));
        display.Get<Piece>().inputs = 63;
        double at = codec::Beside(rig, bcd, left + 640.0, 0.0);
        codec::Beside(rig, display, at, 200.0);
        AlignInput(rig, bcd, 0, memory::OutputPin(from, 0).end.y);
        Lift(rig, bcd, std::min(0.0, floor - GeometryOf(bcd)->body[2].y));
        AlignInput(rig, display, 0, memory::OutputPin(bcd, 0).end.y);
        std::vector<Line> lines;
        for (int i = 0; i < 36; ++i) {
            lines.push_back({from, i, bcd, i});
        }
        Bundle(rig, lines, crossbar::InputsLeft(bcd) - kLead - 8.0);
        for (int i = 0; i < 63; ++i) {
            adder::Wire(rig, bcd, i, display, i);
        }
        return display;
    };
    const pixie::Entity entryBus = BusEnd(rig, PieceKind::Unpack, 36);
    codec::Beside(rig, entryBus, digitsUp + 160.0, 0.0);
    AlignInput(rig, entryBus, 0, digitsBus.end.y);
    adder::Wire(rig, pack36, 0, entryBus, 0);
    calc.entry = showDigits(entryBus, GeometryOf(entryBus)->outputs[0].end.x - 640.0, 1e9);
    calc.entry.Get<Piece>().label = "entry";

    // The calculator folds into three rows, each under the one before and from the same left, so it
    // is about as wide as it is tall: the typing (1 to 3, above), the two slots (4 and 5), and the sum
    // on to the result (6 and on). The buses run down between them, each in a channel of its own.
    const Box row1 = extent(-1e300);
    const double rowLeft = row1.left;

    // 4. Slot A: an unpack of each bus, the slot, its digits decoded, its bits on lights. A slot's
    // outputs: the digits kept (0..35), what it passes on (36..105), the bits kept (106..137).
    const pixie::Entity fromDigits = BusEnd(rig, PieceKind::Unpack, 36);
    const pixie::Entity fromBits = BusEnd(rig, PieceKind::Unpack, 35);
    const pixie::Entity slotA = place(kSlot);
    const pixie::Entity slotB = place(kSlot);
    const pixie::Entity sum = place(kAddSub);
    const pixie::Entity magnitude = place(kMagnitude);
    const pixie::Entity reg = place(kResultRegister);
    const pixie::Entity dabble = place(kDabble);
    const pixie::Entity bcd10 = place(kBcd10);
    if (!slotA || !slotB || !sum || !magnitude || !reg || !dabble || !bcd10) {
        return calc;
    }
    codec::Beside(rig, fromBits, rowLeft + 160.0, 0.0);
    codec::Beside(rig, fromDigits, GeometryOf(fromBits)->outputs[0].end.x, 120.0);
    codec::Beside(rig, slotA, GeometryOf(fromDigits)->outputs[0].end.x, 200.0);
    // Its top well under the first row: its display stands above it, and the buses' channels above that.
    Lift(rig, slotA, row1.bottom + 1600.0 - GeometryOf(slotA)->body[0].y);
    AlignOutput(rig, fromDigits, 0, crossbar::InputPin(slotA, 0).end.y);
    AlignOutput(rig, fromBits, 0, crossbar::InputPin(slotA, 36).end.y);
    for (int i = 0; i < 36; ++i) {
        adder::Wire(rig, fromDigits, i, slotA, i);
    }
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, fromBits, i, slotA, 36 + i);
    }
    // LOAD A, LOAD B (passed on as slot B's LOAD), and CLR.
    Bundle(rig, {{fromBits, 32, slotA, 68}, {fromBits, 33, slotA, 69}, {fromBits, 34, slotA, 70}}, crossbar::InputsLeft(slotA) - kLead - 8.0);
    const auto lightsOf = [&](pixie::Entity slot, char name, std::vector<pixie::Entity>& lights) {
        const PieceGeometry box = *GeometryOf(slot);
        for (int i = 0; i < 32; ++i) {
            const pxPoint pin = box.outputs[static_cast<std::size_t>(106 + i)].end;
            lights.push_back(light(pxPoint(pin.x + 96.0, pin.y), std::format("{}{}", name, i)));
            adder::Wire(rig, slot, 106 + i, lights.back(), 0);
        }
    };
    lightsOf(slotA, 'A', calc.lightsA);
    const double passedTop = memory::OutputPin(slotA, 36).end.y - 64.0;
    // Kept in a local first: MSVC's optimizer read calc's field with an aligned load it is not aligned
    // for, and faulted in Release.
    const pixie::Entity shownA = showDigits(slotA, GeometryOf(calc.lightsA.front())->body[1].x, passedTop);
    calc.displayA = shownA;
    shownA.Get<Piece>().label = "A";
    // The buses down from the first row, each in a channel over the second: the bits' (the inner,
    // left) higher, the digits' lower, so neither crosses the other.
    const double row2Top = extent(row1.bottom + 1.0).top;
    const double downX = crossbar::InputsLeft(fromDigits) - 48.0;
    const double upX = crossbar::InputsLeft(fromBits) - 48.0;
    adder::Wire(rig, pack36, 0, fromDigits, 0,
                {pxPoint(digitsUp, digitsBus.end.y), pxPoint(digitsUp, row2Top - 80.0), pxPoint(downX, row2Top - 80.0),
                 pxPoint(downX, crossbar::InputPin(fromDigits, 0).end.y)});
    adder::Wire(rig, pack35, 0, fromBits, 0,
                {pxPoint(bitsDown, bitsBus.end.y), pxPoint(bitsDown, row2Top - 160.0), pxPoint(upX, row2Top - 160.0),
                 pxPoint(upX, crossbar::InputPin(fromBits, 0).end.y)});

    // 5. Slot B, fed straight from what slot A passes on; NEXT comes in as its LOAD, its own NEXT is
    // left unwired.
    codec::Beside(rig, slotB, GeometryOf(shownA)->body[1].x + 800.0, 0.0);
    AlignInput(rig, slotB, 34, memory::OutputPin(slotA, 70).end.y);
    std::vector<Line> passed;
    for (int i = 0; i < 68; ++i) {
        passed.push_back({slotA, 36 + i, slotB, i});
    }
    passed.push_back({slotA, 104, slotB, 68});
    passed.push_back({slotA, 105, slotB, 70});
    Bundle(rig, passed, crossbar::InputsLeft(slotB) - kLead - 8.0);
    lightsOf(slotB, 'B', calc.lightsB);
    const pixie::Entity shownB = showDigits(slotB, GeometryOf(calc.lightsB.front())->body[1].x, memory::OutputPin(slotB, 36).end.y - 64.0);
    calc.displayB = shownB;
    shownB.Get<Piece>().label = "B";
    // A's bits on a bus of 32 right of its lights; B's on a bus of 33 right of its, CLR first (slot B's
    // passed-on CLR, the pin over its bits), for the register.
    const pixie::Entity packA = BusEnd(rig, PieceKind::Pack, 32);
    const pixie::Entity packB = BusEnd(rig, PieceKind::Pack, 33);
    codec::Beside(rig, packA, GeometryOf(calc.lightsA.front())->body[1].x + 120.0, 0.0);
    AlignInput(rig, packA, 0, memory::OutputPin(calc.lightsA.front(), 0).end.y);
    codec::Beside(rig, packB, GeometryOf(calc.lightsB.front())->body[1].x + 120.0, 0.0);
    AlignInput(rig, packB, 1, memory::OutputPin(calc.lightsB.front(), 0).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, calc.lightsA[static_cast<std::size_t>(i)], 0, packA, i);
        adder::Wire(rig, calc.lightsB[static_cast<std::size_t>(i)], 0, packB, 1 + i);
    }
    adder::Wire(rig, slotB, 105, packB, 0);

    // 6. The third row, under the second: the two buses come down in channels of their own (A's, the
    // left, higher), along under the second row to its left, and down into an unpack each, A's left of
    // B's, whose bits run straight into the sum: B's into its upper half, A's into its lower, under
    // B's unpack.
    const Box row2 = extent(row1.bottom + 1.0);
    const double channelA = row2.bottom + 160.0;
    const double channelB = row2.bottom + 240.0;
    const pixie::Entity unpackA = BusEnd(rig, PieceKind::Unpack, 32);
    const pixie::Entity unpackB = BusEnd(rig, PieceKind::Unpack, 33);
    // Right of AC above, so the face takes AC, SUB, and compute in that order.
    double column = codec::Beside(rig, unpackA, std::max(rowLeft + 160.0, GeometryOf(calc.ac)->body[1].x + 400.0), 0.0);
    column = codec::Beside(rig, unpackB, column, 240.0);
    codec::Beside(rig, sum, column, 200.0);
    Lift(rig, sum, channelB + 360.0 - GeometryOf(sum)->body[0].y);
    AlignOutput(rig, unpackB, 1, crossbar::InputPin(sum, 0).end.y);
    AlignOutput(rig, unpackA, 0, crossbar::InputPin(sum, 32).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, unpackB, 1 + i, sum, i);
        adder::Wire(rig, unpackA, i, sum, 32 + i);
    }
    const Pin busA = memory::OutputPin(packA, 0);
    const Pin busB = memory::OutputPin(packB, 0);
    const double downInA = crossbar::InputsLeft(unpackA) - 48.0;
    const double downInB = crossbar::InputsLeft(unpackB) - 48.0;
    adder::Wire(rig, packA, 0, unpackA, 0,
                {pxPoint(busA.end.x + 48.0, busA.end.y), pxPoint(busA.end.x + 48.0, channelA), pxPoint(downInA, channelA),
                 pxPoint(downInA, crossbar::InputPin(unpackA, 0).end.y)});
    adder::Wire(rig, packB, 0, unpackB, 0,
                {pxPoint(busB.end.x + 48.0, busB.end.y), pxPoint(busB.end.x + 48.0, channelB), pxPoint(downInB, channelB),
                 pxPoint(downInB, crossbar::InputPin(unpackB, 0).end.y)});
    // SUB: a switch just under the sum, up into its lowest pin, right of A's lines.
    const Pin subPin = crossbar::InputPin(sum, 64);
    const pxPoint subAt(subPin.end.x - 160.0, GeometryOf(sum)->body[2].y + 80.0);
    if (device) {
        calc.sub = CreatePiece(rig.world, PieceKind::Power, subAt);
        calc.sub.Get<Piece>().label = "SUB";
        calc.sub.Get<Piece>().on = false;
        UpdateLook(calc.sub, false);
    } else {
        calc.sub = adder::Port(rig, PieceKind::In, subAt, "SUB");
    }
    const Pin subOut = memory::OutputPin(calc.sub, 0);
    adder::Wire(rig, calc.sub, 0, sum, 64, {pxPoint(subPin.end.x - 24.0, subOut.end.y), pxPoint(subPin.end.x - 24.0, subPin.end.y)});

    // The result register: D0 level with S0; CLR from B's bus, up from its unpack, over the sum and
    // down just left of the register; CLK from the compute button above, just right of it.
    double at = codec::Beside(rig, reg, memory::OutputPin(sum, 0).end.x, 240.0);
    AlignInput(rig, reg, 2, memory::OutputPin(sum, 0).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, sum, i, reg, 2 + i);
    }
    const double regLeft = crossbar::InputsLeft(reg);
    const double overSum = GeometryOf(sum)->body[0].y - 80.0;
    const Pin clrOut = memory::OutputPin(unpackB, 0);
    adder::Wire(rig, unpackB, 0, reg, 1,
                {pxPoint(clrOut.end.x + 16.0, clrOut.end.y), pxPoint(clrOut.end.x + 16.0, overSum), pxPoint(regLeft - 40.0, overSum),
                 pxPoint(regLeft - 40.0, crossbar::InputPin(reg, 1).end.y)});
    // The register takes the result when the button falls, through a NOT: a button stays down until
    // the circuit has settled, so the result taken is the settled one, even with SUB just switched.
    calc.compute = CreatePiece(rig.world, PieceKind::Button, pxPoint(regLeft - 320.0, overSum - 160.0));
    calc.compute.Get<Piece>().label = "compute";
    const pixie::Entity fall = memory::GateAt(rig, PieceKind::Not, 1, pxPoint(regLeft - 160.0, 0.0));
    AlignInput(rig, fall, 0, memory::OutputPin(calc.compute, 0).end.y);
    adder::Wire(rig, calc.compute, 0, fall, 0);
    const Pin pressed = memory::OutputPin(fall, 0);
    adder::Wire(rig, fall, 0, reg, 0, {pxPoint(regLeft - 24.0, pressed.end.y), pxPoint(regLeft - 24.0, crossbar::InputPin(reg, 0).end.y)});

    // Its size and sign, on lights S0..S31 and NEG, then into "binary to bcd 32", "bcd 10 to 7 segment",
    // and the display.
    codec::Beside(rig, magnitude, memory::OutputPin(reg, 0).end.x, 200.0);
    AlignInput(rig, magnitude, 0, memory::OutputPin(reg, 0).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, reg, i, magnitude, i);
    }
    for (int i = 0; i <= 32; ++i) {
        const Pin m = memory::OutputPin(magnitude, i);
        const pixie::Entity lit = light(pxPoint(m.end.x + 96.0, m.end.y), i < 32 ? std::format("S{}", i) : std::string("NEG"));
        adder::Wire(rig, magnitude, i, lit, 0);
        if (i < 32) {
            calc.lightsS.push_back(lit);
        } else {
            calc.negative = lit;
        }
    }
    at = codec::Beside(rig, dabble, memory::OutputPin(calc.lightsS.front(), 0).end.x, 200.0);
    AlignInput(rig, dabble, 0, memory::OutputPin(calc.lightsS.front(), 0).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, calc.lightsS[static_cast<std::size_t>(i)], 0, dabble, i);
    }
    at = codec::Beside(rig, bcd10, at, 200.0);
    AlignInput(rig, bcd10, 0, memory::OutputPin(dabble, 0).end.y);
    for (int i = 0; i < 40; ++i) {
        adder::Wire(rig, dabble, i, bcd10, i);
    }
    const pixie::Entity result = CreatePiece(rig.world, PieceKind::Display8, pxPoint(0.0, 0.0));
    result.Get<Piece>().inputs = 77;
    codec::Beside(rig, result, at, 200.0);
    AlignInput(rig, result, 0, memory::OutputPin(bcd10, 0).end.y);
    for (int i = 0; i < 70; ++i) {
        adder::Wire(rig, bcd10, i, result, i);
    }
    // NEG: down under "binary to bcd 32" and "bcd 10 to 7 segment", and up into segment g of the
    // eleventh digit, a minus sign.
    const Pin negOut = memory::OutputPin(calc.negative, 0);
    const Pin minus = crossbar::InputPin(result, 76);
    double negRow = minus.end.y;
    for (const pixie::Entity piece : {dabble, bcd10, calc.negative}) {
        negRow = std::max(negRow, GeometryOf(piece)->body[2].y);
    }
    negRow += 80.0;
    adder::Wire(rig, calc.negative, 0, result, 76,
                {pxPoint(negOut.end.x + 32.0, negOut.end.y), pxPoint(negOut.end.x + 32.0, negRow), pxPoint(minus.end.x - 40.0, negRow),
                 pxPoint(minus.end.x - 40.0, minus.end.y)});
    calc.result = result;
    result.Get<Piece>().label = "=";
    calc.built = true;
    return calc;
}

// The calculator as a device: built as one (BuildCalculator), then made a chip of itself, "calculator":
// its pinpad, AC, SUB, compute, and its four displays (entry, A, B, and the result) on its face, the
// rest sealed behind it, with no pins.
struct CalculatorDevice {
    Calculator parts;
    pixie::Entity device;
};

inline CalculatorDevice BuildCalculatorDevice(Rig& rig, const std::filesystem::path& folder) {
    CalculatorDevice made;
    made.parts = BuildCalculator(rig, folder, true);
    if (!made.parts.built) {
        return made;
    }
    std::vector<pixie::Entity> top;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece&) {
        if (!e.Has<Inside>()) {
            top.push_back(e);
        }
    });
    rig.world.Each<const Wire>([&](pixie::Entity e, const Wire&) {
        if (!e.Has<Inside>()) {
            top.push_back(e);
        }
    });
    made.device = MakeChip(rig.world, top, "calculator", pxPoint(0.0, 0.0));
    return made;
}

// Every template of the calculator, "control" last.
inline bool BuildCalculatorTemplates(const std::filesystem::path& folder) {
    return BuildEvery(folder) && BuildResultTemplates(folder) && BuildControl(folder);
}

} // namespace calculator
