#pragma once

// The anchor of stage 2: a half adder, a full adder of two half-adder chips, and an 8-bit ripple adder
// of eight full-adder chips, each built with the game's own functions in a World of its own and saved
// as a template; and the demo circuit, the 8-bit adder chip between 17 switches and 9 lights. Used by
// the tests and by logic-tests --write-adder.

#include "Rig.hpp"

#include "Chips.hpp"
#include "Saves.hpp"

#include "pixie/runtime/Scene.hpp"

#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

namespace adder {

inline constexpr std::string_view kHalf = "half adder";
inline constexpr std::string_view kFull = "full adder";
inline constexpr std::string_view kEight = "adder 8";
inline constexpr std::string_view kFour = "adder 4";
inline constexpr std::string_view kSixteen = "adder 16";
inline constexpr std::string_view kThirtyTwo = "adder 32";

inline pixie::Entity Port(Rig& rig, PieceKind kind, pxPoint at, std::string label) {
    pixie::Entity port = CreatePiece(rig.world, kind, at);
    port.Get<Piece>().label = std::move(label);
    return port;
}

inline pixie::Entity Gate(Rig& rig, PieceKind kind, pxPoint at) {
    return CreatePiece(rig.world, kind, at);
}

inline pixie::Entity Wire(Rig& rig, pixie::Entity from, int fromPin, pixie::Entity to, int toPin, std::vector<pxPoint> bends = {}) {
    return CreateWire(rig.world, from, to, toPin, std::move(bends), fromPin);
}

// Everything at the top of the rig's World.
inline std::vector<pixie::Entity> TopPieces(Rig& rig) {
    std::vector<pixie::Entity> pieces;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece&) {
        if (!e.Has<Inside>()) {
            pieces.push_back(e);
        }
    });
    return pieces;
}

inline bool Save(Rig& rig, std::string_view name, const std::filesystem::path& folder) {
    return SaveTemplate(rig.world, rig.types, TopPieces(rig), name, folder).ok;
}

inline pixie::Entity Place(Rig& rig, std::string_view name, const std::filesystem::path& folder, pxPoint at) {
    const std::vector<pixie::Entity> placed = PlaceTemplate(rig.world, rig.types, folder / (std::string(name) + ".json"), at);
    return placed.empty() ? pixie::Entity{} : placed.front();
}

// A and B into an XOR (the sum, S) and an AND (the carry, C).
inline bool BuildHalf(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity a = Port(rig, PieceKind::In, pxPoint(-224.0, -64.0), "A");
    const pixie::Entity b = Port(rig, PieceKind::In, pxPoint(-224.0, 64.0), "B");
    const pixie::Entity sum = Gate(rig, PieceKind::Xor, pxPoint(0.0, -64.0));
    const pixie::Entity carry = Gate(rig, PieceKind::And, pxPoint(0.0, 64.0));
    const pixie::Entity s = Port(rig, PieceKind::Out, pxPoint(224.0, -64.0), "S");
    const pixie::Entity c = Port(rig, PieceKind::Out, pxPoint(224.0, 64.0), "C");
    Wire(rig, a, 0, sum, 0);
    Wire(rig, a, 0, carry, 0, {pxPoint(-160.0, 48.0)});
    Wire(rig, b, 0, sum, 1, {pxPoint(-112.0, -48.0)});
    Wire(rig, b, 0, carry, 1);
    Wire(rig, sum, 0, s, 0);
    Wire(rig, carry, 0, c, 0);
    return Save(rig, kHalf, folder);
}

// Two half adders and an OR: S = A xor B xor Cin, Cout = A·B + Cin·(A xor B).
inline bool BuildFull(const std::filesystem::path& folder) {
    Rig rig;
    const pixie::Entity a = Port(rig, PieceKind::In, pxPoint(-352.0, -96.0), "A");
    const pixie::Entity b = Port(rig, PieceKind::In, pxPoint(-352.0, -32.0), "B");
    const pixie::Entity cin = Port(rig, PieceKind::In, pxPoint(-352.0, 96.0), "Cin");
    const pixie::Entity first = Place(rig, kHalf, folder, pxPoint(-160.0, -64.0));
    const pixie::Entity second = Place(rig, kHalf, folder, pxPoint(48.0, 32.0));
    const pixie::Entity any = Gate(rig, PieceKind::Or, pxPoint(240.0, 112.0));
    const pixie::Entity s = Port(rig, PieceKind::Out, pxPoint(384.0, -32.0), "S");
    const pixie::Entity cout = Port(rig, PieceKind::Out, pxPoint(384.0, 112.0), "Cout");
    if (!first || !second) {
        return false;
    }
    Wire(rig, a, 0, first, 0);
    Wire(rig, b, 0, first, 1);
    Wire(rig, first, 0, second, 0);
    Wire(rig, cin, 0, second, 1);
    Wire(rig, second, 0, s, 0);
    Wire(rig, first, 1, any, 0, {pxPoint(-64.0, 96.0)});
    Wire(rig, second, 1, any, 1);
    Wire(rig, any, 0, cout, 0);
    return Save(rig, kFull, folder);
}

// `bits` full adders, each one's carry into the next: Cin, A0.., B0.. in, S0.. and Cout out.
inline bool BuildRipple(const std::filesystem::path& folder, int bits, std::string_view name) {
    Rig rig;
    constexpr double kRow = 128.0;
    pixie::Entity carry = Port(rig, PieceKind::In, pxPoint(-352.0, -112.0), "Cin");
    int carryPin = 0;
    for (int i = 0; i < bits; ++i) {
        const double y = i * kRow;
        const pixie::Entity a = Port(rig, PieceKind::In, pxPoint(-352.0, y - 32.0), std::format("A{}", i));
        const pixie::Entity b = Port(rig, PieceKind::In, pxPoint(-352.0, y), std::format("B{}", i));
        const pixie::Entity full = Place(rig, kFull, folder, pxPoint(0.0, y));
        const pixie::Entity s = Port(rig, PieceKind::Out, pxPoint(352.0, y - 16.0), std::format("S{}", i));
        if (!full) {
            return false;
        }
        Wire(rig, a, 0, full, 0);
        Wire(rig, b, 0, full, 1);
        Wire(rig, carry, carryPin, full, 2, {pxPoint(-160.0, y - 64.0), pxPoint(-96.0, y + 24.0)});
        Wire(rig, full, 0, s, 0);
        carry = full;
        carryPin = 1;
    }
    const pixie::Entity cout = Port(rig, PieceKind::Out, pxPoint(352.0, bits * kRow), "Cout");
    Wire(rig, carry, carryPin, cout, 0);
    return Save(rig, name, folder);
}

inline bool BuildEight(const std::filesystem::path& folder) {
    return BuildRipple(folder, 8, kEight);
}

inline bool BuildFour(const std::filesystem::path& folder) {
    return BuildRipple(folder, 4, kFour);
}

// A chip's input or output pin by its port's label; -1 when it has none.
inline int PinOf(Rig& rig, pixie::Entity chip, std::string_view label, bool input) {
    const ChipPorts ports = PortsOf(rig.world, chip);
    const std::vector<pixie::Entity>& list = input ? ports.inputs : ports.outputs;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] && list[i].Get<Piece>().label == label) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Twice as wide: two chips of `half` (`halfBits` each), the low one's Cout into the high one's Cin,
// with their own ports Cin, A0.., B0.. and S0.., Cout, saved as `name`.
inline bool BuildDouble(const std::filesystem::path& folder, std::string_view half, int halfBits, std::string_view name) {
    Rig rig;
    const pixie::Entity low = Place(rig, half, folder, pxPoint(0.0, 0.0));
    if (!low) {
        return false;
    }
    const pxVec2 box = BoxHalfSize(low.Get<Piece>());
    const double gap = 2.0 * box.y + 128.0;
    const pixie::Entity high = Place(rig, half, folder, pxPoint(0.0, gap));
    if (!high) {
        return false;
    }
    const auto pinY = [&](pixie::Entity chip, std::string_view label, bool input) {
        const int pin = PinOf(rig, chip, label, input);
        const PieceGeometry geometry = *GeometryOf(chip);
        return input ? geometry.inputs[static_cast<std::size_t>(pin)].end.y : geometry.outputs[static_cast<std::size_t>(pin)].end.y;
    };
    // Snapped to the grid, as a player would place them, but at their pins' heights.
    const auto port = [&](PieceKind kind, double x, double y, std::string label) { return Port(rig, kind, pxPoint(x, y), std::move(label)); };
    const pixie::Entity cin = port(PieceKind::In, -320.0, pinY(low, "Cin", true), "Cin");
    Wire(rig, cin, 0, low, PinOf(rig, low, "Cin", true));
    for (int i = 0; i < 2 * halfBits; ++i) {
        const pixie::Entity chip = i < halfBits ? low : high;
        const int bit = i % halfBits;
        for (const char side : {'A', 'B'}) {
            const std::string inner = std::format("{}{}", side, bit);
            const pixie::Entity in = port(PieceKind::In, -320.0, pinY(chip, inner, true), std::format("{}{}", side, i));
            Wire(rig, in, 0, chip, PinOf(rig, chip, inner, true));
        }
        const std::string inner = std::format("S{}", bit);
        const pixie::Entity out = port(PieceKind::Out, 320.0, pinY(chip, inner, false), std::format("S{}", i));
        Wire(rig, chip, PinOf(rig, chip, inner, false), out, 0);
    }
    // The carry, around the gap between the two chips: right out of the low one, down, left, and
    // into the high one's Cin from the left.
    const double right = box.x + 48.0;
    const double left = -box.x - 48.0;
    const double middle = box.y + 64.0;
    Wire(rig, low, PinOf(rig, low, "Cout", false), high, PinOf(rig, high, "Cin", true),
         {pxPoint(right, middle), pxPoint(left, middle)});
    const pixie::Entity cout = port(PieceKind::Out, 320.0, pinY(high, "Cout", false), "Cout");
    Wire(rig, high, PinOf(rig, high, "Cout", false), cout, 0);
    return Save(rig, name, folder);
}

inline bool BuildSixteen(const std::filesystem::path& folder) {
    return BuildDouble(folder, kEight, 8, kSixteen);
}

inline bool BuildThirtyTwo(const std::filesystem::path& folder) {
    return BuildDouble(folder, kSixteen, 16, kThirtyTwo);
}

inline bool BuildAll(const std::filesystem::path& folder) {
    return BuildHalf(folder) && BuildFull(folder) && BuildEight(folder);
}

// Every adder: half, full, 4, 8, 16, and 32 bits.
inline bool BuildEvery(const std::filesystem::path& folder) {
    return BuildAll(folder) && BuildFour(folder) && BuildSixteen(folder) && BuildThirtyTwo(folder);
}

// The 8-bit adder chip with an In port (a switch) on each of its inputs and an Out port (a light) on
// each of its outputs, set to `a` + `b`.
struct Demo {
    pixie::Entity chip;
    pixie::Entity cin;
    std::vector<pixie::Entity> a;
    std::vector<pixie::Entity> b;
    std::vector<pixie::Entity> sum;
    pixie::Entity cout;
};

inline Demo BuildDemoOf(Rig& rig, const std::filesystem::path& folder, std::string_view name, std::uint64_t a, std::uint64_t b) {
    Demo demo;
    demo.chip = Place(rig, name, folder, pxPoint(0.0, 0.0));
    if (!demo.chip) {
        return demo;
    }
    const PieceGeometry geometry = *GeometryOf(demo.chip);
    const ChipPorts ports = PortsOf(rig.world, demo.chip);
    // A switch on each input, at the height of its pin, labelled as its port.
    for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
        const pxPoint pin = geometry.inputs[i].end;
        const std::string label = ports.inputs[i].Get<Piece>().label;
        const pixie::Entity in = Port(rig, PieceKind::In, pxPoint(pin.x - 160.0, pin.y), label);
        Wire(rig, in, 0, demo.chip, static_cast<int>(i));
        if (label == "Cin") {
            demo.cin = in;
        } else if (label[0] == 'A') {
            demo.a.push_back(in);
        } else {
            demo.b.push_back(in);
        }
    }
    for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
        const pxPoint pin = geometry.outputs[i].end;
        const std::string label = ports.outputs[i].Get<Piece>().label;
        const pixie::Entity out = Port(rig, PieceKind::Out, pxPoint(pin.x + 160.0, pin.y), label);
        Wire(rig, demo.chip, static_cast<int>(i), out, 0);
        (label == "Cout" ? demo.cout : demo.sum.emplace_back()) = out;
    }
    for (std::size_t bit = 0; bit < demo.a.size() && bit < demo.b.size(); ++bit) {
        demo.a[bit].Get<Piece>().on = ((a >> bit) & 1) != 0;
        demo.b[bit].Get<Piece>().on = ((b >> bit) & 1) != 0;
    }
    demo.cin.Get<Piece>().on = false;
    return demo;
}

inline Demo BuildDemo8(Rig& rig, const std::filesystem::path& folder, int a = 100, int b = 55) {
    return BuildDemoOf(rig, folder, kEight, static_cast<std::uint64_t>(a), static_cast<std::uint64_t>(b));
}

// Marks a piece to evaluate again; one without its state yet gets it marked on the next step.
inline void Mark(pixie::Entity piece) {
    if (auto* state = piece.TryGet<PieceState>()) {
        state->dirty = true;
    }
}

// Sets the switches to `a` + `b` + `cin`.
inline void Set(Demo& demo, int a, int b, bool cin) {
    for (int bit = 0; bit < 8; ++bit) {
        demo.a[static_cast<std::size_t>(bit)].Get<Piece>().on = ((a >> bit) & 1) != 0;
        demo.b[static_cast<std::size_t>(bit)].Get<Piece>().on = ((b >> bit) & 1) != 0;
        Mark(demo.a[static_cast<std::size_t>(bit)]);
        Mark(demo.b[static_cast<std::size_t>(bit)]);
    }
    demo.cin.Get<Piece>().on = cin;
    Mark(demo.cin);
}

// What the lights say at any width: S0.. and Cout, as a number.
inline std::uint64_t ReadWide(const Demo& demo) {
    std::uint64_t value = 0;
    for (std::size_t bit = 0; bit < demo.sum.size(); ++bit) {
        value |= OutputOf(demo.sum[bit]) ? std::uint64_t{1} << bit : 0;
    }
    return value | (OutputOf(demo.cout) ? std::uint64_t{1} << demo.sum.size() : 0);
}

// What the lights say: S0..S7 and Cout, as a number.
inline int Read(const Demo& demo) {
    int value = 0;
    for (int bit = 0; bit < 8; ++bit) {
        value |= OutputOf(demo.sum[static_cast<std::size_t>(bit)]) ? 1 << bit : 0;
    }
    return value | (OutputOf(demo.cout) ? 256 : 0);
}

// Whether nothing is left to happen: no piece marked to evaluate, and no change on its way down a wire.
inline bool Quiet(Rig& rig) {
    bool quiet = true;
    rig.world.Each<const PieceState>([&](pixie::Entity, const PieceState& state) { quiet = quiet && !state.dirty; });
    rig.world.Each<const WireState>([&](pixie::Entity, const WireState& state) { quiet = quiet && state.front >= 1.0; });
    return quiet && ChipsSettled(rig.world);
}

// Runs until the circuit is quiet, at most `limit` steps; returns what `read` says then.
template<typename F>
int Settle(Rig& rig, F read, int limit = 20000) {
    rig.Run(2);
    for (int step = 0; step < limit && !Quiet(rig); ++step) {
        rig.Run(1);
    }
    return read();
}

} // namespace adder
