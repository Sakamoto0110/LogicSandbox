#pragma once

// The calculator's parts, each a template of templates, down to gates.
//
// Typing a number: the pinpad's digits go through the encoder into "digits 9", which shifts each new
// digit in at the right, and out through "bcd 9 to 7 segment" onto a 9-digit display:
//
// - "digits 9": B0..B3 (a digit's bits), K, and CLR in; at each rising K every digit moves one place
//   left and the new one comes in as digit 0; CLR clears them. Four "shift register 9"s, one per bit:
//   bit b of digit k comes out as B<b>D<k>, bit by bit (B0D0..B0D8, B1D0, ...);
// - "bcd 9 to 7 segment": those in, in the same order, and the segments of the digits out, a..g of
//   digit 0 first (0a..0g, 1a, ...), as the numeric display takes them. A "bcd to 7 segment" per digit,
//   fed through the crossbar, which takes each digit's four bits out of the bit-by-bit order;
// - "bcd 10 to 7 segment": the same for 10 digits, which come in digit by digit (B0D0..B3D0, B0D1,
//   ...), as "binary to bcd 32" gives them.
//
// The number in binary: "accumulator" takes d0..d3 (a digit), K, and CLR, and at each rising K makes
// its 32 bits E (E0..E31) E * 10 + d; CLR clears them:
//
// - "times ten": E0..E31 in, E * 10 out (N0..N31): an "adder 32" whose A is E three bits up (E * 8)
//   and whose B is E one bit up (E * 2), through the crossbar;
// - "plus digit": d0..d3 and N0..N31 in, N + d out (P0..P31): an "adder 32";
// - "register 32" (and "register 36"): D0.., CLK, and CLR in, Q0.. out: "register 8"s (and a "register
//   4");
// - "accumulator": the three in a row, each one's outputs straight into the next one's inputs, the
//   register's through lights E0..E31 and back over the top into "times ten".
//
// Used by the tests and by logic-tests --write-saves.

#include "Memory.hpp"

#include <format>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace calculator {

inline constexpr std::string_view kShift9 = "shift register 9";
inline constexpr std::string_view kDigits9 = "digits 9";
inline constexpr std::string_view kBcd9 = "bcd 9 to 7 segment";
inline constexpr std::string_view kBcd10 = "bcd 10 to 7 segment";
inline constexpr std::string_view kRegister32 = "register 32";
inline constexpr std::string_view kTimesTen = "times ten";
inline constexpr std::string_view kPlusDigit = "plus digit";
inline constexpr std::string_view kAccumulator = "accumulator";
inline constexpr std::string_view kRegister36 = "register 36";
inline constexpr std::string_view kSlot = "slot";
inline constexpr std::string_view kNumberEntry = "number entry";

inline constexpr std::array<std::string_view, 11> kNames = {kShift9,      kDigits9,    kBcd9,   kBcd10,       kRegister32, kTimesTen,
                                                            kPlusDigit,   kAccumulator, kRegister36, kSlot,  kNumberEntry};

// A template's pins by their ports' labels, inputs and outputs.
struct Pins {
    std::map<std::string, int> in;
    std::map<std::string, int> out;
    int inputs = 0;
};

inline Pins PinsOf(const std::filesystem::path& folder, std::string_view name) {
    Rig rig;
    Pins pins;
    const pixie::Entity chip = adder::Place(rig, name, folder, pxPoint(0.0, 0.0));
    if (!chip) {
        return pins;
    }
    const ChipPorts ports = PortsOf(rig.world, chip);
    for (std::size_t i = 0; i < ports.inputs.size(); ++i) {
        pins.in[ports.inputs[i].Get<Piece>().label] = static_cast<int>(i);
    }
    for (std::size_t i = 0; i < ports.outputs.size(); ++i) {
        pins.out[ports.outputs[i].Get<Piece>().label] = static_cast<int>(i);
    }
    pins.inputs = static_cast<int>(ports.inputs.size());
    return pins;
}

inline bool BuildDigits(const std::filesystem::path& folder, int digits, std::string_view name, std::string_view shift) {
    Rig rig;
    enum { B0, B1, B2, B3, K, CLR };
    std::vector<codec::Sink> sinks;
    for (int bit = 0; bit < 4; ++bit) {
        std::vector<std::string> outs;
        for (int digit = 0; digit < digits; ++digit) {
            outs.push_back(std::format("B{}D{}", bit, digit));
        }
        sinks.push_back({PieceKind::Chip, "", {B0 + bit, K, CLR}, shift, outs});
    }
    const codec::Plane plane = codec::BuildPlane(rig, folder, {"B0", "B1", "B2", "B3", "K", "CLR"}, sinks);
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

inline bool BuildBcd(const std::filesystem::path& folder, int digits, std::string_view name, bool digitByDigit = false) {
    Rig rig;
    std::vector<std::string> inputs;
    for (int bit = 0; bit < 4; ++bit) {
        for (int digit = 0; digit < digits; ++digit) {
            inputs.push_back(std::format("B{}D{}", bit, digit));
        }
    }
    const auto row = [&](int bit, int digit) { return digitByDigit ? 4 * digit + bit : bit * digits + digit; };
    if (digitByDigit) {
        for (int digit = 0; digit < digits; ++digit) {
            for (int bit = 0; bit < 4; ++bit) {
                inputs[static_cast<std::size_t>(row(bit, digit))] = std::format("B{}D{}", bit, digit);
            }
        }
    }
    std::vector<codec::Sink> sinks;
    for (int digit = 0; digit < digits; ++digit) {
        std::vector<std::string> outs;
        for (int segment = 0; segment < 7; ++segment) {
            outs.push_back(std::format("{}{}", digit, static_cast<char>('a' + segment)));
        }
        sinks.push_back({PieceKind::Chip, "", {row(0, digit), row(1, digit), row(2, digit), row(3, digit)}, codec::kDecoder, outs});
    }
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, sinks);
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

// An "adder 32" fed through the crossbar: `a(i)` and `b(i)` the sources of its A and B bits (-1: none),
// its sums out as <out>0..<out>31.
template<typename A, typename B>
bool BuildAdding(const std::filesystem::path& folder, const std::vector<std::string>& inputs, A a, B b, std::string_view out,
                 std::string_view name) {
    const Pins pins = PinsOf(folder, adder::kThirtyTwo);
    if (pins.inputs == 0) {
        return false;
    }
    std::vector<int> from(static_cast<std::size_t>(pins.inputs), -1);
    for (int i = 0; i < 32; ++i) {
        from[static_cast<std::size_t>(pins.in.at(std::format("A{}", i)))] = a(i);
        from[static_cast<std::size_t>(pins.in.at(std::format("B{}", i)))] = b(i);
    }
    std::vector<std::string> outs;
    for (int i = 0; i < 32; ++i) {
        if (pins.out.at(std::format("S{}", i)) != i) {
            return false;
        }
        outs.push_back(std::format("{}{}", out, i));
    }
    Rig rig;
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, {{PieceKind::Chip, "", from, adder::kThirtyTwo, outs}});
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

inline bool BuildTimesTen(const std::filesystem::path& folder) {
    std::vector<std::string> inputs;
    for (int i = 0; i < 32; ++i) {
        inputs.push_back(std::format("E{}", i));
    }
    return BuildAdding(folder, inputs, [](int i) { return i >= 3 ? i - 3 : -1; }, [](int i) { return i >= 1 ? i - 1 : -1; }, "N",
                       kTimesTen);
}

inline bool BuildPlusDigit(const std::filesystem::path& folder) {
    std::vector<std::string> inputs = {"d0", "d1", "d2", "d3"};
    for (int i = 0; i < 32; ++i) {
        inputs.push_back(std::format("N{}", i));
    }
    return BuildAdding(folder, inputs, [](int i) { return 4 + i; }, [](int i) { return i < 4 ? i : -1; }, "P", kPlusDigit);
}

// A register of `bits` (a multiple of 4): "register 8"s, and a "register 4" for the last four when
// they are left over, through the crossbar on one clock. D0.., CLK, CLR in; or CLK, CLR, D0.. when
// `clockOnTop`.
inline bool BuildRegisterWide(const std::filesystem::path& folder, int bits, std::string_view name, bool clockOnTop = false) {
    Rig rig;
    std::vector<std::string> inputs;
    const int data = clockOnTop ? 2 : 0;
    const int clock = clockOnTop ? 0 : bits;
    if (clockOnTop) {
        inputs = {"CLK", "CLR"};
    }
    for (int i = 0; i < bits; ++i) {
        inputs.push_back(std::format("D{}", i));
    }
    if (!clockOnTop) {
        inputs.push_back("CLK");
        inputs.push_back("CLR");
    }
    std::vector<codec::Sink> sinks;
    for (int first = 0; first < bits;) {
        const int size = bits - first >= 8 ? 8 : 4;
        std::vector<int> from;
        std::vector<std::string> outs;
        for (int i = 0; i < size; ++i) {
            from.push_back(data + first + i);
            outs.push_back(std::format("Q{}", first + i));
        }
        from.push_back(clock);
        from.push_back(clock + 1);
        sinks.push_back({PieceKind::Chip, "", from, size == 8 ? memory::kRegister8 : memory::kRegister4, outs});
        first += size;
    }
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, sinks);
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

// A slot keeps a number: its 9 digits (B<b>D<k>, as "digits 9" gives them) and its 32 bits (E0..E31),
// taken when LOAD rises; CLR clears it. In: the digits, the bits, LOAD, NEXT, CLR. Out: the digits
// kept; what came in, passed on to the next slot (the digits, the bits, NEXT as its LOAD, and CLR, so
// they line up with its inputs); the bits kept. A "register 36" and a "register 32" through the
// crossbar.
inline bool BuildSlot(const std::filesystem::path& folder) {
    Rig rig;
    std::vector<std::string> inputs;
    for (int bit = 0; bit < 4; ++bit) {
        for (int digit = 0; digit < 9; ++digit) {
            inputs.push_back(std::format("B{}D{}", bit, digit));
        }
    }
    for (int i = 0; i < 32; ++i) {
        inputs.push_back(std::format("E{}", i));
    }
    inputs.push_back("LOAD");
    inputs.push_back("NEXT");
    inputs.push_back("CLR");
    std::vector<int> digitsFrom;
    std::vector<std::string> digitsOut;
    for (int i = 0; i < 36; ++i) {
        digitsFrom.push_back(i);
        digitsOut.push_back(inputs[static_cast<std::size_t>(i)]);
    }
    digitsFrom.push_back(68);
    digitsFrom.push_back(70);
    std::vector<int> bitsFrom;
    std::vector<std::string> bitsOut;
    for (int i = 0; i < 32; ++i) {
        bitsFrom.push_back(36 + i);
        bitsOut.push_back(std::format("E{}", i));
    }
    bitsFrom.push_back(68);
    bitsFrom.push_back(70);
    std::vector<codec::Sink> sinks = {{PieceKind::Chip, "", digitsFrom, kRegister36, digitsOut}};
    // What came in, passed on to the next slot: the digits, the bits, NEXT as its LOAD, and CLR.
    for (int i = 0; i < 68; ++i) {
        sinks.push_back({PieceKind::Out, ">" + inputs[static_cast<std::size_t>(i)], {i}});
    }
    sinks.push_back({PieceKind::Out, ">LOAD", {69}});
    sinks.push_back({PieceKind::Out, ">CLR", {70}});
    sinks.push_back({PieceKind::Chip, "", bitsFrom, kRegister32, bitsOut});
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, sinks);
    return !plane.sinks.empty() && codec::Save(rig, kSlot, folder);
}

// "times ten", "plus digit", and "register 32" in a row; the register's Q through lights E0..E31 and
// back over the top into "times ten", each line nested inside the ones below it (the top one the
// innermost) so none crosses another. d0..d3 come in just left of "plus digit", above the bits from
// "times ten"; K and CLR just left of the register, under the bits from "plus digit".
inline bool BuildAccumulator(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity times = adder::Place(rig, kTimesTen, folder, pxPoint(0.0, 0.0));
    const pixie::Entity plus = adder::Place(rig, kPlusDigit, folder, pxPoint(0.0, 0.0));
    const pixie::Entity reg = adder::Place(rig, kRegister32, folder, pxPoint(0.0, 0.0));
    if (!times || !plus || !reg) {
        return false;
    }
    double x = codec::Beside(rig, times, 0.0, 0.0);
    x = codec::Beside(rig, plus, x, 240.0);
    x = codec::Beside(rig, reg, x, 240.0);
    const auto lift = [&](pixie::Entity piece, double dy) {
        const pxPoint at = piece.Get<pixie::Transform2D>().position;
        crossbar::MoveTo(rig.world, piece, pxPoint(at.x, at.y + dy));
    };
    lift(plus, GeometryOf(times)->outputs[0].end.y - crossbar::InputPin(plus, 4).end.y);
    lift(reg, GeometryOf(plus)->outputs[0].end.y - crossbar::InputPin(reg, 0).end.y);
    for (int i = 0; i < 32; ++i) {
        adder::Wire(rig, times, i, plus, 4 + i);
        adder::Wire(rig, plus, i, reg, i);
    }
    const double plusLeft = crossbar::InputsLeft(plus);
    for (int j = 0; j < 4; ++j) {
        const pixie::Entity d = adder::Port(rig, PieceKind::In, pxPoint(plusLeft - 64.0, crossbar::InputPin(plus, j).end.y), std::format("d{}", j));
        adder::Wire(rig, d, 0, plus, j);
    }
    const double regLeft = crossbar::InputsLeft(reg);
    const pixie::Entity k = adder::Port(rig, PieceKind::In, pxPoint(regLeft - 64.0, crossbar::InputPin(reg, 32).end.y), "K");
    const pixie::Entity clr = adder::Port(rig, PieceKind::In, pxPoint(regLeft - 64.0, crossbar::InputPin(reg, 33).end.y), "CLR");
    adder::Wire(rig, k, 0, reg, 32);
    adder::Wire(rig, clr, 0, reg, 33);

    // The lights, and the lines back.
    const PieceGeometry box = *GeometryOf(reg);
    double top = 0.0;
    for (const pixie::Entity piece : {times, plus, reg}) {
        const PieceGeometry geometry = *GeometryOf(piece);
        for (const pxPoint corner : geometry.body) {
            top = std::min(top, corner.y);
        }
    }
    top -= 64.0;
    const double timesLeft = crossbar::InputsLeft(times);
    for (int i = 0; i < 32; ++i) {
        const pxPoint pin = box.outputs[static_cast<std::size_t>(i)].end;
        const pixie::Entity light = adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 96.0, pin.y), std::format("E{}", i));
        adder::Wire(rig, reg, i, light, 0);
        const double out = GeometryOf(light)->outputs[0].end.x;
        const double right = out + kLead + 16.0 * (i + 1);
        const double over = top - 16.0 * i;
        const double left = timesLeft - kLead - 16.0 * (i + 1);
        adder::Wire(rig, light, 0, times, i,
                    {pxPoint(right, pin.y), pxPoint(right, over), pxPoint(left, over), pxPoint(left, crossbar::InputPin(times, i).end.y)});
    }
    return codec::Save(rig, kAccumulator, folder);
}

// "number entry": what a pinpad types onto a numeric display. D0..D9, K, and CLR in, as the pinpad gives
// them; the encoder, "digits 9", and "bcd 9 to 7 segment" in a row, as the pinpad demo had them; the
// segments out, a..g of digit 0 first (0a..0g, 1a, ...), as the numeric display takes them.
inline bool BuildNumberEntry(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity encoder = adder::Place(rig, codec::kEncoder, folder, pxPoint(0.0, 0.0));
    const pixie::Entity digits = adder::Place(rig, kDigits9, folder, pxPoint(0.0, 0.0));
    const pixie::Entity bcd = adder::Place(rig, kBcd9, folder, pxPoint(0.0, 0.0));
    if (!encoder || !digits || !bcd) {
        return false;
    }
    double x = codec::Beside(rig, encoder, 0.0, 0.0);
    x = codec::Beside(rig, digits, x, 288.0);
    codec::Beside(rig, bcd, x, 160.0);
    const pxPoint at = encoder.Get<pixie::Transform2D>().position;
    crossbar::MoveTo(rig.world, encoder, pxPoint(at.x, at.y + crossbar::InputPin(digits, 0).end.y - GeometryOf(encoder)->outputs[0].end.y));
    const double left = crossbar::InputsLeft(encoder) - 96.0;
    for (int digit = 0; digit <= 9; ++digit) {
        const pixie::Entity port = adder::Port(rig, PieceKind::In, pxPoint(left, crossbar::InputPin(encoder, digit).end.y), std::format("D{}", digit));
        adder::Wire(rig, port, 0, encoder, digit);
    }
    for (int bit = 0; bit < 4; ++bit) {
        adder::Wire(rig, encoder, bit, digits, bit);
    }
    // K and CLR: under the encoder, right, and up into "digits 9" (K turning first).
    const double under = GeometryOf(encoder)->body[2].y + 64.0;
    const double inLeft = crossbar::InputsLeft(digits);
    const pixie::Entity k = adder::Port(rig, PieceKind::In, pxPoint(left, under), "K");
    const pixie::Entity clr = adder::Port(rig, PieceKind::In, pxPoint(left, under + 48.0), "CLR");
    adder::Wire(rig, k, 0, digits, 4, {pxPoint(inLeft - 64.0, under), pxPoint(inLeft - 64.0, crossbar::InputPin(digits, 4).end.y)});
    adder::Wire(rig, clr, 0, digits, 5,
                {pxPoint(inLeft - 40.0, under + 48.0), pxPoint(inLeft - 40.0, crossbar::InputPin(digits, 5).end.y)});
    for (int i = 0; i < 36; ++i) {
        adder::Wire(rig, digits, i, bcd, i);
    }
    for (int i = 0; i < 63; ++i) {
        const Pin out = memory::OutputPin(bcd, i);
        const pixie::Entity port = adder::Port(rig, PieceKind::Out, pxPoint(out.end.x + 96.0, out.end.y),
                                               std::format("{}{}", i / 7, static_cast<char>('a' + i % 7)));
        adder::Wire(rig, bcd, i, port, 0);
    }
    return codec::Save(rig, kNumberEntry, folder);
}

// Every template here, after the codec's, the memories', and the adders' they are made of.
inline bool BuildEvery(const std::filesystem::path& folder) {
    return memory::BuildShift(folder, 9, kShift9) && BuildDigits(folder, 9, kDigits9, kShift9) && BuildBcd(folder, 9, kBcd9) &&
           BuildBcd(folder, 10, kBcd10, true) && BuildRegisterWide(folder, 32, kRegister32) && BuildTimesTen(folder) &&
           BuildPlusDigit(folder) && BuildAccumulator(folder) && BuildRegisterWide(folder, 36, kRegister36) && BuildSlot(folder) &&
           BuildNumberEntry(folder);
}

// A wire from an output to an input, to be routed with its neighbours.
struct Line {
    pixie::Entity from;
    int fromPin = 0;
    pixie::Entity to;
    int toPin = 0;
};

inline void Lift(Rig& rig, pixie::Entity piece, double dy) {
    const pxPoint at = piece.Get<pixie::Transform2D>().position;
    crossbar::MoveTo(rig.world, piece, pxPoint(at.x, at.y + dy));
}

// Moves `piece` up or down so that its input `pin` ends at height `y` (or its output, `output`).
inline void AlignInput(Rig& rig, pixie::Entity piece, int pin, double y) {
    Lift(rig, piece, y - crossbar::InputPin(piece, pin).end.y);
}

inline void AlignOutput(Rig& rig, pixie::Entity piece, int pin, double y) {
    Lift(rig, piece, y - memory::OutputPin(piece, pin).end.y);
}

// Wires each line with one run up or down, at x no further right than `right`, 16 apart: the lines that
// go down turn the further right the higher they start, those that go up the further right the lower
// they start, and a line that goes neither runs straight. Their sources and their targets are in the
// same order top to bottom, so none crosses another.
inline void Bundle(Rig& rig, const std::vector<Line>& lines, double right) {
    std::vector<std::size_t> down;
    std::vector<std::size_t> up;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const double from = memory::OutputPin(lines[i].from, lines[i].fromPin).end.y;
        const double to = crossbar::InputPin(lines[i].to, lines[i].toPin).end.y;
        if (std::abs(to - from) < 1e-6) {
            adder::Wire(rig, lines[i].from, lines[i].fromPin, lines[i].to, lines[i].toPin);
        } else {
            (to > from ? down : up).push_back(i);
        }
    }
    const auto fromY = [&](std::size_t i) { return memory::OutputPin(lines[i].from, lines[i].fromPin).end.y; };
    std::sort(down.begin(), down.end(), [&](std::size_t a, std::size_t b) { return fromY(a) < fromY(b); });
    std::sort(up.begin(), up.end(), [&](std::size_t a, std::size_t b) { return fromY(a) > fromY(b); });
    for (const std::vector<std::size_t>* set : {&down, &up}) {
        for (std::size_t rank = 0; rank < set->size(); ++rank) {
            const Line& line = lines[(*set)[rank]];
            const double x = right - 16.0 * static_cast<double>(rank);
            adder::Wire(rig, line.from, line.fromPin, line.to, line.toPin,
                        {pxPoint(x, memory::OutputPin(line.from, line.fromPin).end.y), pxPoint(x, crossbar::InputPin(line.to, line.toPin).end.y)});
        }
    }
}


// The pinpad demo: a pinpad into "number entry" (its digits, K, and CLR), and on into a 9-digit
// display, each one's outputs straight into the next one's inputs.
struct Demo {
    pixie::Entity pinpad;
    pixie::Entity entry;
    pixie::Entity display;
};

inline Demo BuildDemo(Rig& rig, const std::filesystem::path& folder) {
    Demo demo;
    demo.pinpad = CreatePiece(rig.world, PieceKind::Pinpad, pxPoint(0.0, 0.0));
    demo.entry = adder::Place(rig, kNumberEntry, folder, pxPoint(0.0, 0.0));
    demo.display = CreatePiece(rig.world, PieceKind::Display8, pxPoint(0.0, 0.0));
    demo.display.Get<Piece>().inputs = 63;
    if (!demo.entry) {
        return demo;
    }
    // Along X, the entry and the display centered on 0, the pinpad's D0 level with the entry's.
    double x = codec::Beside(rig, demo.pinpad, -1200.0, 0.0);
    x = codec::Beside(rig, demo.entry, x + 400.0, 0.0);
    codec::Beside(rig, demo.display, x, 160.0);
    AlignOutput(rig, demo.pinpad, 0, crossbar::InputPin(demo.entry, 0).end.y);
    AlignInput(rig, demo.display, 0, memory::OutputPin(demo.entry, 0).end.y);
    std::vector<Line> keys;
    for (int pin = 0; pin <= kPinpadClr; ++pin) {
        keys.push_back({demo.pinpad, pin, demo.entry, pin});
    }
    Bundle(rig, keys, crossbar::InputsLeft(demo.entry) - kLead - 8.0);
    for (int i = 0; i < 63; ++i) {
        adder::Wire(rig, demo.entry, i, demo.display, i);
    }
    return demo;
}

// The segments digit `digit` of the display lights, a (bit 0) to g (bit 6).
inline int Segments(Rig& rig, pixie::Entity display, int digit) {
    const std::vector<bool> inputs = InputsOf(rig.world, display);
    int segments = 0;
    for (int i = 0; i < 7; ++i) {
        segments |= inputs[static_cast<std::size_t>(digit * 7 + i)] ? 1 << i : 0;
    }
    return segments;
}

// What the display shows, read back as a number: each digit's segments matched to a digit's; -1 when a
// digit shows none of them.
inline long long Shown(Rig& rig, pixie::Entity display) {
    long long value = 0;
    for (int digit = DisplayDigits(display.Get<Piece>()) - 1; digit >= 0; --digit) {
        const int segments = Segments(rig, display, digit);
        int found = -1;
        for (int d = 0; d <= 9; ++d) {
            if (codec::kSegments[static_cast<std::size_t>(d)] == segments) {
                found = d;
            }
        }
        if (found < 0) {
            return -1;
        }
        value = value * 10 + found;
    }
    return value;
}

// What a display whose leftmost digit is a sign shows: the other digits' number, negative when the
// sign shows a minus (segment g alone); nothing (LLONG_MIN) when a digit or the sign shows anything else.
inline long long ShownSigned(Rig& rig, pixie::Entity display) {
    const int sign = DisplayDigits(display.Get<Piece>()) - 1;
    long long value = 0;
    for (int digit = sign - 1; digit >= 0; --digit) {
        const int segments = Segments(rig, display, digit);
        const auto found = std::find(codec::kSegments.begin(), codec::kSegments.end(), segments);
        if (found == codec::kSegments.end()) {
            return std::numeric_limits<long long>::min();
        }
        value = value * 10 + (found - codec::kSegments.begin());
    }
    const int minus = Segments(rig, display, sign);
    if (minus != 0 && minus != 0b1000000) {
        return std::numeric_limits<long long>::min();
    }
    return minus != 0 ? -value : value;
}

// Runs until the pinpad has sent every press, every button has fallen (a button falls a step after
// the circuit settles), and nothing is left to happen.
inline bool Settle(Rig& rig, pixie::Entity pinpad, int limit = 200000) {
    for (int step = 0; step < limit; ++step) {
        const auto& state = pinpad.Get<PieceState>();
        bool buttonsUp = true;
        rig.world.Each<const Piece, const PieceState>([&](pixie::Entity, const Piece& piece, const PieceState& button) {
            buttonsUp = buttonsUp && !(piece.kind == PieceKind::Button && button.level);
        });
        if (state.phase == 0 && state.presses.empty() && buttonsUp && adder::Quiet(rig)) {
            return true;
        }
        rig.Run(1);
    }
    return false;
}

} // namespace calculator
