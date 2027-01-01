#pragma once

// The calculator's result: A + B or A - B in binary, kept when Compute is pressed, and its digits
// with a sign. Each a template of templates, down to gates:
//
// - "add 3 products" and "add 3 sums": the two planes of "add 3";
// - "add 3": A0..A3 (a BCD digit, 0 to 9) in, O0..O3 out: the digit, plus 3 when it is 5 or more.
//   O3 = A3 + A2·A1 + A2·A0, O2 = A3·A0 + A2·nA1·nA0, O1 = A3·nA0 + nA2·A1 + A1·A0,
//   O0 = nA3·nA2·A0 + A2·A1·nA0 + A3·nA0;
// - "binary to bcd 32": B0..B31 in, the 10 digits of that number out, digit 0's B0..B3 first
//   (B0D0, B1D0, .., B3D9). Double dabble without a clock: the bits come in from the top, the
//   highest first, each shifting the digits one place down; before each shift, an "add 3" on every
//   digit that can be 5 or more. The digits run as rows, a staircase of jogs moving them all one row
//   down at each shift, so none crosses another;
// - "invert b if sub": B0..B31, A0..A31, and SUB in; X = B xor SUB (32 XORs), A, and SUB out;
// - "add with carry in": X0..X31, A0..A31, and C in; S = A + X + C out: an "adder 32" through the
//   crossbar, C its Cin;
// - "add or subtract 32": B0..B31, A0..A31, and SUB in, S0..S31 out: A + B, or A - B when SUB is 1
//   (A + not B + 1, in two's complement). The two in a row;
// - "result register": CLK, CLR, and D0..D31 in, Q0..Q31 out: a "register 32" with its clock and its
//   clear on top, so lines from above reach them without crossing the bits;
// - "invert if negative": D0..D31 in; X0..X30 = D xor D31, and N = D31 out;
// - "add if negative": X0..X30 and N in; M = X + N and NEG = N out: an "adder 32", N its Cin;
// - "magnitude 32": D0..D31 (two's complement) in; M0..M31 (its size) and NEG (it is below 0) out.
//   The two in a row.
//
// Used by the tests and by logic-tests --write-saves.

#include "Calculator.hpp"

#include <cstdint>
#include <optional>

namespace calculator {

inline constexpr std::string_view kAdd3Products = "add 3 products";
inline constexpr std::string_view kAdd3Sums = "add 3 sums";
inline constexpr std::string_view kAdd3 = "add 3";
inline constexpr std::string_view kDabble = "binary to bcd 32";
inline constexpr std::string_view kInvertB = "invert b if sub";
inline constexpr std::string_view kAddCarry = "add with carry in";
inline constexpr std::string_view kAddSub = "add or subtract 32";
inline constexpr std::string_view kResultRegister = "result register";
inline constexpr std::string_view kInvertNegative = "invert if negative";
inline constexpr std::string_view kAddNegative = "add if negative";
inline constexpr std::string_view kMagnitude = "magnitude 32";

inline constexpr std::array<std::string_view, 11> kResultNames = {kAdd3Products, kAdd3Sums,       kAdd3,           kDabble,
                                                                  kInvertB,      kAddCarry,       kAddSub,         kResultRegister,
                                                                  kInvertNegative, kAddNegative, kMagnitude};

// A0..A3 and their inverses in; A3 out as it came, then P1 = A2·A1, P2 = A2·A0, P3 = A3·A0,
// P4 = A2·nA1·nA0, P5 = A3·nA0, P6 = nA2·A1, P7 = A1·A0, P8 = nA3·nA2·A0, P9 = A2·A1·nA0.
inline bool BuildAdd3Products(const std::filesystem::path& folder) {
    Rig rig;
    enum { A0, nA0, A1, nA1, A2, nA2, A3, nA3 };
    const codec::Plane plane = codec::BuildPlane(rig, folder, {"A0", "!A0", "A1", "!A1", "A2", "!A2", "A3", "!A3"},
                                                 {{PieceKind::Out, "A3", {A3}},
                                                  {PieceKind::And, "P1", {A2, A1}},
                                                  {PieceKind::And, "P2", {A2, A0}},
                                                  {PieceKind::And, "P3", {A3, A0}},
                                                  {PieceKind::And, "P4", {A2, nA1, nA0}},
                                                  {PieceKind::And, "P5", {A3, nA0}},
                                                  {PieceKind::And, "P6", {nA2, A1}},
                                                  {PieceKind::And, "P7", {A1, A0}},
                                                  {PieceKind::And, "P8", {nA3, nA2, A0}},
                                                  {PieceKind::And, "P9", {A2, A1, nA0}}});
    return !plane.sinks.empty() && codec::Save(rig, kAdd3Products, folder);
}

// A3 and P1..P9 in; O0 = P8 + P9 + P5, O1 = P5 + P6 + P7, O2 = P3 + P4, O3 = A3 + P1 + P2 out.
inline bool BuildAdd3Sums(const std::filesystem::path& folder) {
    Rig rig;
    enum { A3, P1, P2, P3, P4, P5, P6, P7, P8, P9 };
    const codec::Plane plane = codec::BuildPlane(rig, folder, {"A3", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "P9"},
                                                 {{PieceKind::Or, "O0", {P8, P9, P5}},
                                                  {PieceKind::Or, "O1", {P5, P6, P7}},
                                                  {PieceKind::Or, "O2", {P3, P4}},
                                                  {PieceKind::Or, "O3", {A3, P1, P2}}});
    return !plane.sinks.empty() && codec::Save(rig, kAdd3Sums, folder);
}

// A0..A3 in, O0..O3 out: the two planes in a row.
inline bool BuildAdd3(const std::filesystem::path& folder) {
    Rig rig;
    const std::vector<pixie::Entity> chips = codec::Row(rig, folder, {kAdd3Products, kAdd3Sums});
    if (chips.empty()) {
        return false;
    }
    const PieceGeometry first = *GeometryOf(chips.front());
    for (std::size_t bit = 0; bit < first.inputs.size(); ++bit) {
        const pxPoint pin = first.inputs[bit].end;
        const pixie::Entity in = adder::Port(rig, PieceKind::In, pxPoint(pin.x - 128.0, pin.y), std::format("A{}", bit));
        adder::Wire(rig, in, 0, chips.front(), static_cast<int>(bit));
    }
    const PieceGeometry last = *GeometryOf(chips.back());
    for (std::size_t bit = 0; bit < last.outputs.size(); ++bit) {
        const pxPoint pin = last.outputs[bit].end;
        const pixie::Entity out = adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 128.0, pin.y), std::format("O{}", bit));
        adder::Wire(rig, chips.back(), static_cast<int>(bit), out, 0);
    }
    return codec::Save(rig, kAdd3, folder);
}

// B0..B31 in, from the top, above the rows; the 40 rows of the 10 digits, digit 0's bit 0 the top
// row, a row's weight growing downwards. At step k (k bits in so far) an "add 3" stands on each digit
// d that can be 5 or more (2^k - 1 >= 5 * 10^d), then every row moves one row down, the lowest first,
// and bit 31 - k comes down into row 0. A row's line runs from the output that last set it to the
// input that next reads it, through every jog on the way; a row nothing has set yet is 0, and an
// input it would feed is left unwired.
inline bool BuildDabble(const std::filesystem::path& folder) {
    Rig rig;
    constexpr int kBits = 32;
    constexpr int kRows = 40;
    constexpr double kRow = kPinPitch + 8.0;
    constexpr double kStair = 12.0;
    constexpr double kJog = 20.0;
    const auto rowY = [&](int row) { return row * kRow; };
    struct Run {
        pixie::Entity from;
        int pin = 0;
        std::vector<pxPoint> bends;
        double y = 0.0;
    };
    std::vector<std::optional<Run>> rows(static_cast<std::size_t>(kRows) + 2);
    std::vector<pixie::Entity> bits;
    for (int i = 0; i < kBits; ++i) {
        bits.push_back(adder::Port(rig, PieceKind::In, pxPoint(0.0, rowY(i - kBits)), std::format("B{}", i)));
    }
    bool wired = true;
    // A run on into input `pin` of `to`: along its row, then up or down to the pin just before it.
    const auto finish = [&](const Run& run, pixie::Entity to, int pin) {
        const Pin in = crossbar::InputPin(to, pin);
        std::vector<pxPoint> bends = run.bends;
        if (std::abs(in.end.y - run.y) > 1e-6) {
            bends.push_back(pxPoint(in.end.x - kJog, run.y));
            bends.push_back(pxPoint(in.end.x - kJog, in.end.y));
        }
        wired = adder::Wire(rig, run.from, run.pin, to, pin, std::move(bends)) && wired;
    };
    double x = memory::OutputPin(bits[0], 0).end.x + 48.0;
    for (int k = 0; k < kBits; ++k) {
        // The "add 3"s, in one column.
        const std::uint64_t most = (std::uint64_t{1} << k) - 1;
        double right = x;
        std::uint64_t power = 1;
        for (int d = 0; d < kRows / 4 && most >= 5 * power; ++d, power *= 10) {
            const pixie::Entity cell = adder::Place(rig, kAdd3, folder, pxPoint(0.0, 0.0));
            if (!cell) {
                return false;
            }
            const double center = rowY(4 * d) + 1.5 * kRow;
            crossbar::MoveTo(rig.world, cell, pxPoint(0.0, center));
            crossbar::MoveTo(rig.world, cell, pxPoint(x + 40.0 - crossbar::InputPin(cell, 0).end.x, center));
            for (int b = 0; b < 4; ++b) {
                std::optional<Run>& row = rows[static_cast<std::size_t>(4 * d + b)];
                if (row) {
                    finish(*row, cell, b);
                }
                const Pin out = memory::OutputPin(cell, b);
                Run next{cell, b, {}, out.end.y};
                if (std::abs(out.end.y - rowY(4 * d + b)) > 1e-6) {
                    next.bends = {pxPoint(out.end.x + kJog, out.end.y), pxPoint(out.end.x + kJog, rowY(4 * d + b))};
                    next.y = rowY(4 * d + b);
                }
                row = std::move(next);
                right = std::max(right, out.end.x + kJog);
            }
        }
        x = right + 40.0;
        // The shift: each row one down, the lowest first, so a row leaves before the one above comes.
        int lowest = -1;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
            lowest = rows[static_cast<std::size_t>(r)] ? r : lowest;
        }
        if (lowest + 1 >= static_cast<int>(rows.size())) {
            return false;
        }
        for (int r = lowest; r >= 0; --r) {
            std::optional<Run>& row = rows[static_cast<std::size_t>(r)];
            if (row) {
                const double jog = x + (lowest - r) * kStair;
                row->bends.push_back(pxPoint(jog, rowY(r)));
                row->bends.push_back(pxPoint(jog, rowY(r + 1)));
                row->y = rowY(r + 1);
            }
            rows[static_cast<std::size_t>(r) + 1] = std::move(row);
            row.reset();
        }
        x += (lowest + 1) * kStair + 24.0;
        // The next bit, down from the top into row 0.
        const int bit = kBits - 1 - k;
        const Pin from = memory::OutputPin(bits[static_cast<std::size_t>(bit)], 0);
        rows[0] = Run{bits[static_cast<std::size_t>(bit)], 0, {pxPoint(x, from.end.y), pxPoint(x, rowY(0))}, rowY(0)};
        x += 32.0;
    }
    // The digits out, B0D0 at the top.
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        if (r >= kRows) {
            if (rows[static_cast<std::size_t>(r)]) {
                return false;
            }
            continue;
        }
        const pixie::Entity out = adder::Port(rig, PieceKind::Out, pxPoint(x + 80.0, rowY(r)), std::format("B{}D{}", r % 4, r / 4));
        if (const std::optional<Run>& row = rows[static_cast<std::size_t>(r)]) {
            finish(*row, out, 0);
        }
    }
    return wired && codec::Save(rig, kDabble, folder);
}

// An "adder 32" fed through the crossbar from `inputs`: its A bit i from row a(i), its B bit from
// b(i), its Cin from row `carry` (-1: none), its sums out as <out>0..<out>31; then `after`, more
// sinks under it.
template<typename A, typename B>
bool BuildCarrying(const std::filesystem::path& folder, const std::vector<std::string>& inputs, A a, B b, int carry, std::string_view out,
                   std::vector<codec::Sink> after, std::string_view name) {
    const Pins pins = PinsOf(folder, adder::kThirtyTwo);
    if (pins.inputs == 0) {
        return false;
    }
    std::vector<int> from(static_cast<std::size_t>(pins.inputs), -1);
    for (int i = 0; i < 32; ++i) {
        from[static_cast<std::size_t>(pins.in.at(std::format("A{}", i)))] = a(i);
        from[static_cast<std::size_t>(pins.in.at(std::format("B{}", i)))] = b(i);
    }
    from[static_cast<std::size_t>(pins.in.at("Cin"))] = carry;
    std::vector<std::string> outs;
    for (int i = 0; i < 32; ++i) {
        if (pins.out.at(std::format("S{}", i)) != i) {
            return false;
        }
        outs.push_back(std::format("{}{}", out, i));
    }
    std::vector<codec::Sink> sinks = {{PieceKind::Chip, "", from, adder::kThirtyTwo, outs}};
    sinks.insert(sinks.end(), after.begin(), after.end());
    Rig rig;
    const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, sinks);
    return !plane.sinks.empty() && codec::Save(rig, name, folder);
}

// Two chips in a row, `first`'s outputs straight into `second`'s inputs, with In ports labelled
// `inputs` and Out ports labelled `outputs`, saved as `name`.
inline bool BuildPair(const std::filesystem::path& folder, std::string_view first, std::string_view second,
                      const std::vector<std::string>& inputs, const std::vector<std::string>& outputs, std::string_view name) {
    Rig rig;
    const std::vector<pixie::Entity> chips = codec::Row(rig, folder, {first, second});
    if (chips.empty()) {
        return false;
    }
    const PieceGeometry head = *GeometryOf(chips.front());
    const PieceGeometry tail = *GeometryOf(chips.back());
    if (head.inputs.size() != inputs.size() || tail.outputs.size() != outputs.size()) {
        return false;
    }
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const pxPoint pin = head.inputs[i].end;
        const pixie::Entity in = adder::Port(rig, PieceKind::In, pxPoint(pin.x - 128.0, pin.y), inputs[i]);
        adder::Wire(rig, in, 0, chips.front(), static_cast<int>(i));
    }
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        const pxPoint pin = tail.outputs[i].end;
        const pixie::Entity out = adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 128.0, pin.y), outputs[i]);
        adder::Wire(rig, chips.back(), static_cast<int>(i), out, 0);
    }
    return codec::Save(rig, name, folder);
}

inline std::vector<std::string> Labels(std::string_view prefix, int count) {
    std::vector<std::string> labels;
    for (int i = 0; i < count; ++i) {
        labels.push_back(std::format("{}{}", prefix, i));
    }
    return labels;
}

inline bool BuildAddSub(const std::filesystem::path& folder) {
    // B xor SUB, A and SUB passed on.
    std::vector<std::string> inputs = Labels("B", 32);
    const std::vector<std::string> a = Labels("A", 32);
    inputs.insert(inputs.end(), a.begin(), a.end());
    inputs.push_back("SUB");
    std::vector<codec::Sink> invert;
    for (int i = 0; i < 32; ++i) {
        invert.push_back({PieceKind::Xor, std::format("X{}", i), {i, 64}});
    }
    for (int i = 0; i < 32; ++i) {
        invert.push_back({PieceKind::Out, std::format("A{}", i), {32 + i}});
    }
    invert.push_back({PieceKind::Out, "SUB", {64}});
    {
        Rig rig;
        const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, invert);
        if (plane.sinks.empty() || !codec::Save(rig, kInvertB, folder)) {
            return false;
        }
    }
    // A + X + SUB.
    std::vector<std::string> sums = Labels("X", 32);
    sums.insert(sums.end(), a.begin(), a.end());
    sums.push_back("C");
    if (!BuildCarrying(folder, sums, [](int i) { return 32 + i; }, [](int i) { return i; }, 64, "S", {}, kAddCarry)) {
        return false;
    }
    return BuildPair(folder, kInvertB, kAddCarry, inputs, Labels("S", 32), kAddSub);
}

inline bool BuildMagnitude(const std::filesystem::path& folder) {
    // D xor D31 for the 31 lower bits, D31 passed on as N.
    const std::vector<std::string> inputs = Labels("D", 32);
    std::vector<codec::Sink> invert;
    for (int i = 0; i < 31; ++i) {
        invert.push_back({PieceKind::Xor, std::format("X{}", i), {i, 31}});
    }
    invert.push_back({PieceKind::Out, "N", {31}});
    {
        Rig rig;
        const codec::Plane plane = codec::BuildPlane(rig, folder, inputs, invert);
        if (plane.sinks.empty() || !codec::Save(rig, kInvertNegative, folder)) {
            return false;
        }
    }
    // X + N, and N passed on as NEG.
    std::vector<std::string> sums = Labels("X", 31);
    sums.push_back("N");
    if (!BuildCarrying(folder, sums, [](int i) { return i < 31 ? i : -1; }, [](int) { return -1; }, 31, "M",
                       {{PieceKind::Out, "NEG", {31}}}, kAddNegative)) {
        return false;
    }
    std::vector<std::string> outputs = Labels("M", 32);
    outputs.push_back("NEG");
    return BuildPair(folder, kInvertNegative, kAddNegative, inputs, outputs, kMagnitude);
}

// Every template here, after the calculator's they are made of.
inline bool BuildResultTemplates(const std::filesystem::path& folder) {
    return BuildAdd3Products(folder) && BuildAdd3Sums(folder) && BuildAdd3(folder) && BuildDabble(folder) && BuildAddSub(folder) &&
           BuildRegisterWide(folder, 32, kResultRegister, true) && BuildMagnitude(folder);
}

} // namespace calculator
