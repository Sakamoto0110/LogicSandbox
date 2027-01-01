#pragma once

// The second and third anchors: from a key to a digit on the display. An encoder turns the keypad's
// ten one-hot outputs into the digit's four bits (BCD), and a decoder turns the four bits into the
// seven segments a to g. Each is a template of templates, down to gates:
//
// - "or 5": an OR of five inputs, an OR4 and an OR2;
// - "encoder 10 to 4": D0..D9 in, B0..B3 out; B0 = D1+D3+D5+D7+D9 (an "or 5"), B1 = D2+D3+D6+D7,
//   B2 = D4+D5+D6+D7, B3 = D8+D9;
// - "inverter 4": B0..B3 in; each bit out as it is and inverted, B0, nB0, B1, nB1, ...;
// - "and plane": the eight of them in; B0..B3, nB1, nB2 out as they came, then the nine products the
//   segments need, P1..P9;
// - "or plane": those fifteen in; each segment an OR of some of them, a..g out;
// - "bcd to 7 segment": B0..B3 in, a..g out; an "inverter 4", an "and plane", and an "or plane" in a
//   row, each one's outputs straight into the next one's inputs.
//
// The planes are wired by the crossbar (Crossbar.hpp), so no two wires touch. Used by the tests and
// by logic-tests --write-saves.

#include "Adder.hpp"
#include "Crossbar.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace codec {

inline constexpr std::string_view kOrFive = "or 5";
inline constexpr std::string_view kEncoder = "encoder 10 to 4";
inline constexpr std::string_view kInverter = "inverter 4";
inline constexpr std::string_view kAndPlane = "and plane";
inline constexpr std::string_view kOrPlane = "or plane";
inline constexpr std::string_view kDecoder = "bcd to 7 segment";

// The segments each digit lights, a (bit 0) to g (bit 6).
inline constexpr std::array<int, 10> kSegments = {0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
                                                  0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111};

inline pixie::Entity Gate(Rig& rig, PieceKind kind, int inputs) {
    const pixie::Entity gate = CreatePiece(rig.world, kind, pxPoint(0.0, 0.0));
    gate.Get<Piece>().inputs = InputCount(kind, inputs);
    return gate;
}

// Saves the circuit as a template, only when no two of its wires from different outputs touch: a
// player could not have drawn it otherwise.
inline bool Save(Rig& rig, std::string_view name, const std::filesystem::path& folder) {
    if (const int touching = crossbar::Crossings(rig.world); touching != 0) {
        std::fprintf(stderr, "%s: %d pairs of wires touch\n", std::string(name).c_str(), touching);
        return false;
    }
    return adder::Save(rig, name, folder);
}

// What feeds a sink of a plane: an Out port of its own (the source passes through), a gate, or a chip
// of a template. `from` holds the source of each of its inputs, top to bottom; -1 leaves that input to
// be wired by hand. A gate's or a chip's output goes to an Out port labelled `out`, unless it is empty;
// a chip's outputs, from the top, to Out ports labelled `outs`, when it has those.
struct Sink {
    PieceKind kind = PieceKind::Or;
    std::string out;
    std::vector<int> from;
    std::string_view chip = {};
    std::vector<std::string> outs = {};
};

// A plane as built: its sinks, left to right, and where the crossbar put things.
struct Plane {
    std::vector<pixie::Entity> sinks;
    crossbar::Layout layout;
};

// In ports labelled `inputs`, the sinks wired by the crossbar, and each gate's or chip's output along
// its row to an Out port at the right. An input "!X" is a NOT of the input just above it, X, with a row
// of its own. `sinks` are in the order of the chip's outputs, top to bottom, so they stand right to
// left. Returns nothing when a chip's template is missing.
inline Plane BuildPlane(Rig& rig, const std::filesystem::path& folder, const std::vector<std::string>& inputs,
                        std::vector<Sink> sinks) {
    std::vector<pixie::Entity> sources;
    for (const std::string& label : inputs) {
        sources.push_back(label.starts_with('!') && !sources.empty() ? Gate(rig, PieceKind::Not, 1)
                                                                     : adder::Port(rig, PieceKind::In, pxPoint(0.0, 0.0), label));
    }
    std::reverse(sinks.begin(), sinks.end());
    std::vector<pixie::Entity> pieces;
    std::vector<crossbar::Link> links;
    for (const Sink& sink : sinks) {
        pixie::Entity piece;
        if (sink.kind == PieceKind::Out) {
            piece = adder::Port(rig, PieceKind::Out, pxPoint(0.0, 0.0), sink.out);
        } else if (sink.kind == PieceKind::Chip) {
            piece = adder::Place(rig, sink.chip, folder, pxPoint(0.0, 0.0));
        } else {
            piece = Gate(rig, sink.kind, static_cast<int>(sink.from.size()));
        }
        if (!piece) {
            return {};
        }
        for (std::size_t pin = 0; pin < sink.from.size(); ++pin) {
            if (sink.from[pin] >= 0) {
                links.push_back({sink.from[pin], static_cast<int>(pieces.size()), static_cast<int>(pin)});
            }
        }
        pieces.push_back(piece);
    }
    std::vector<int> routed;
    for (const Sink& sink : sinks) {
        routed.push_back(!sink.outs.empty() ? static_cast<int>(sink.outs.size()) : 1);
    }
    const crossbar::Layout layout = crossbar::Build(rig.world, sources, pieces, links, routed);
    // Each NOT fed from the row above: right out of the port, down, and into the NOT.
    for (std::size_t i = 1; i < sources.size(); ++i) {
        if (sources[i].Get<Piece>().kind == PieceKind::Not) {
            const Pin from = *GeometryOf(sources[i - 1])->Output();
            const Pin to = crossbar::InputPin(sources[i], 0);
            const double down = from.end.x + kLead + 10.0;
            adder::Wire(rig, sources[i - 1], 0, sources[i], 0, {pxPoint(down, from.end.y), pxPoint(down, to.end.y)});
        }
    }
    for (std::size_t i = 0; i < sinks.size(); ++i) {
        if (sinks[i].kind == PieceKind::Out) {
            continue;
        }
        const std::vector<std::string> labels = !sinks[i].outs.empty() ? sinks[i].outs : std::vector<std::string>{sinks[i].out};
        for (std::size_t k = 0; k < labels.size(); ++k) {
            if (labels[k].empty()) {
                continue;
            }
            const Pin out = *GeometryOf(pieces[i])->Output(k);
            const double row = layout.rows[i][k];
            const double turn = layout.turns[i][k];
            const pixie::Entity port = adder::Port(rig, PieceKind::Out, pxPoint(layout.portX, row), labels[k]);
            adder::Wire(rig, pieces[i], static_cast<int>(k), port, 0, {pxPoint(turn, out.end.y), pxPoint(turn, row)});
        }
    }
    return {pieces, layout};
}

// I0..I3 into an OR4 (on the left), its output and I4 into an OR2. The OR4's output runs under the band and comes up
// into the OR2's lower input, just right of I4's column, which feeds the upper.
inline bool BuildOrFive(const std::filesystem::path& folder) {
    Rig rig;
    const Plane plane =
        BuildPlane(rig, folder, {"I0", "I1", "I2", "I3", "I4"}, {{PieceKind::Or, "O", {4, -1}}, {PieceKind::Or, "", {0, 1, 2, 3}}});
    if (plane.sinks.size() != 2) {
        return false;
    }
    const pixie::Entity four = plane.sinks[0];
    const pixie::Entity two = plane.sinks[1];
    const double right = GeometryOf(four)->Output()->end.x + kLead;
    const double under = plane.layout.belowBand;
    const double up = crossbar::InputsLeft(two) - 2.0 * kLead;
    adder::Wire(rig, four, 0, two, 1, {pxPoint(right, under), pxPoint(up, under), pxPoint(up, crossbar::InputPin(two, 1).end.y)});
    return Save(rig, kOrFive, folder);
}

// D0..D9 in (one-hot, as the keypad gives them), the digit's bits B0..B3 out. D0 feeds nothing: 0 is
// no bit set.
inline bool BuildEncoder(const std::filesystem::path& folder) {
    Rig rig;
    std::vector<std::string> digits;
    for (int d = 0; d <= 9; ++d) {
        digits.push_back(std::format("D{}", d));
    }
    const Plane plane = BuildPlane(rig, folder, digits,
                                                         {{PieceKind::Chip, "B0", {1, 3, 5, 7, 9}, kOrFive},
                                                          {PieceKind::Or, "B1", {2, 3, 6, 7}},
                                                          {PieceKind::Or, "B2", {4, 5, 6, 7}},
                                                          {PieceKind::Or, "B3", {8, 9}}});
    return !plane.sinks.empty() && Save(rig, kEncoder, folder);
}

// B0..B3 in; each bit out as it is and through a NOT, Bi above nBi.
inline bool BuildInverter(const std::filesystem::path& folder) {
    Rig rig;
    constexpr double kRow = 192.0;
    constexpr double kFork = -128.0;
    for (int bit = 0; bit < 4; ++bit) {
        const double y = bit * kRow;
        const pixie::Entity in = adder::Port(rig, PieceKind::In, pxPoint(-256.0, y), std::format("B{}", bit));
        const pixie::Entity same = adder::Port(rig, PieceKind::Out, pxPoint(256.0, y - 48.0), std::format("B{}", bit));
        const pixie::Entity flip = Gate(rig, PieceKind::Not, 1);
        crossbar::MoveTo(rig.world, flip, pxPoint(0.0, y + 48.0));
        const pixie::Entity inverted = adder::Port(rig, PieceKind::Out, pxPoint(256.0, y + 48.0), std::format("nB{}", bit));
        adder::Wire(rig, in, 0, same, 0, {pxPoint(kFork, y), pxPoint(kFork, y - 48.0)});
        adder::Wire(rig, in, 0, flip, 0, {pxPoint(kFork, y), pxPoint(kFork, y + 48.0)});
        adder::Wire(rig, flip, 0, inverted, 0);
    }
    return Save(rig, kInverter, folder);
}

// The bits and their inverses in; out, B0..B3, nB1, nB2 as they came, then the products:
// P1 = B2·B0, P2 = nB2·nB0, P3 = nB1·nB0, P4 = B1·B0, P5 = nB2·B1, P6 = B1·nB0, P7 = B2·nB1·B0,
// P8 = B2·nB1, P9 = B2·nB0.
inline bool BuildAndPlane(const std::filesystem::path& folder) {
    Rig rig;
    enum { B0, nB0, B1, nB1, B2, nB2, B3, nB3 };
    const Plane plane = BuildPlane(rig, folder, {"B0", "nB0", "B1", "nB1", "B2", "nB2", "B3", "nB3"},
                                                         {{PieceKind::Out, "B0", {B0}},
                                                          {PieceKind::Out, "B1", {B1}},
                                                          {PieceKind::Out, "B2", {B2}},
                                                          {PieceKind::Out, "B3", {B3}},
                                                          {PieceKind::Out, "nB1", {nB1}},
                                                          {PieceKind::Out, "nB2", {nB2}},
                                                          {PieceKind::And, "P1", {B2, B0}},
                                                          {PieceKind::And, "P2", {nB2, nB0}},
                                                          {PieceKind::And, "P3", {nB1, nB0}},
                                                          {PieceKind::And, "P4", {B1, B0}},
                                                          {PieceKind::And, "P5", {nB2, B1}},
                                                          {PieceKind::And, "P6", {B1, nB0}},
                                                          {PieceKind::And, "P7", {B2, nB1, B0}},
                                                          {PieceKind::And, "P8", {B2, nB1}},
                                                          {PieceKind::And, "P9", {B2, nB0}}});
    return !plane.sinks.empty() && Save(rig, kAndPlane, folder);
}

// The and plane's fifteen outputs in; each segment an OR of some of them:
// a = B3 + B1 + P1 + P2, b = nB2 + P3 + P4, c = B2 + nB1 + B0, d = B3 + P2 + P5 + P6 + P7 (an "or 5"),
// e = P2 + P6, f = B3 + P3 + P8 + P9, g = B3 + P8 + P5 + P6.
inline bool BuildOrPlane(const std::filesystem::path& folder) {
    Rig rig;
    enum { B0, B1, B2, B3, nB1, nB2, P1, P2, P3, P4, P5, P6, P7, P8, P9 };
    const Plane plane =
        BuildPlane(rig, folder, {"B0", "B1", "B2", "B3", "nB1", "nB2", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "P9"},
                   {{PieceKind::Or, "a", {B3, B1, P1, P2}},
                    {PieceKind::Or, "b", {nB2, P3, P4}},
                    {PieceKind::Or, "c", {B2, nB1, B0}},
                    {PieceKind::Chip, "d", {B3, P2, P5, P6, P7}, kOrFive},
                    {PieceKind::Or, "e", {P2, P6}},
                    {PieceKind::Or, "f", {B3, P3, P8, P9}},
                    {PieceKind::Or, "g", {B3, P8, P5, P6}}});
    return !plane.sinks.empty() && Save(rig, kOrPlane, folder);
}

// Moves `piece` onto the height 0 with its left end (its body or its inputs' ends) `gap` right of `x`,
// and returns its right end (its body or its outputs' ends): pieces in a row, along X, whatever their
// width.
inline double Beside(Rig& rig, pixie::Entity piece, double x, double gap) {
    crossbar::MoveTo(rig.world, piece, pxPoint(0.0, 0.0));
    const PieceGeometry geometry = *GeometryOf(piece);
    double left = 0.0;
    double right = 0.0;
    for (const pxPoint corner : geometry.body) {
        left = std::min(left, corner.x);
        right = std::max(right, corner.x);
    }
    for (const Pin& pin : geometry.inputs) {
        left = std::min(left, pin.end.x);
    }
    for (const Pin& pin : geometry.outputs) {
        right = std::max(right, pin.end.x);
    }
    crossbar::MoveTo(rig.world, piece, pxPoint(x + gap - left, 0.0));
    return x + gap - left + right;
}

// Chips in a row, centered on one height, each one's outputs straight into the next one's inputs.
// Returns them, or nothing when a template is missing.
inline std::vector<pixie::Entity> Row(Rig& rig, const std::filesystem::path& folder, std::initializer_list<std::string_view> names) {
    std::vector<pixie::Entity> chips;
    double x = 0.0;
    for (const std::string_view name : names) {
        const pixie::Entity chip = adder::Place(rig, name, folder, pxPoint(0.0, 0.0));
        if (!chip) {
            return {};
        }
        x = Beside(rig, chip, x, 160.0);
        if (!chips.empty()) {
            for (std::size_t pin = 0; pin < GeometryOf(chip)->inputs.size(); ++pin) {
                adder::Wire(rig, chips.back(), static_cast<int>(pin), chip, static_cast<int>(pin));
            }
        }
        chips.push_back(chip);
    }
    return chips;
}

// B0..B3 in, the segments a..g out: an inverter 4, an and plane, and an or plane in a row.
inline bool BuildDecoder(const std::filesystem::path& folder) {
    Rig rig;
    const std::vector<pixie::Entity> chips = Row(rig, folder, {kInverter, kAndPlane, kOrPlane});
    if (chips.empty()) {
        return false;
    }
    const PieceGeometry first = *GeometryOf(chips.front());
    for (std::size_t bit = 0; bit < first.inputs.size(); ++bit) {
        const pxPoint pin = first.inputs[bit].end;
        const pixie::Entity in = adder::Port(rig, PieceKind::In, pxPoint(pin.x - 128.0, pin.y), std::format("B{}", bit));
        adder::Wire(rig, in, 0, chips.front(), static_cast<int>(bit));
    }
    const PieceGeometry last = *GeometryOf(chips.back());
    for (std::size_t segment = 0; segment < last.outputs.size(); ++segment) {
        const pxPoint pin = last.outputs[segment].end;
        const pixie::Entity out =
            adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 128.0, pin.y), std::string(1, static_cast<char>('a' + segment)));
        adder::Wire(rig, chips.back(), static_cast<int>(segment), out, 0);
    }
    return Save(rig, kDecoder, folder);
}

// Every template here, the ones inside first.
inline bool BuildEvery(const std::filesystem::path& folder) {
    return BuildOrFive(folder) && BuildEncoder(folder) && BuildInverter(folder) && BuildAndPlane(folder) && BuildOrPlane(folder) &&
           BuildDecoder(folder);
}

// The template names, the ones inside first.
inline constexpr std::array<std::string_view, 6> kNames = {kOrFive, kEncoder, kInverter, kAndPlane, kOrPlane, kDecoder};

// The keypad into the encoder, the encoder's bits into four lights and on into the decoder, and the
// decoder into the display, all centered on one height.
struct Demo {
    pixie::Entity keypad;
    pixie::Entity encoder;
    std::array<pixie::Entity, 4> bits{};
    pixie::Entity decoder;
    pixie::Entity display;
};

inline Demo BuildDemo(Rig& rig, const std::filesystem::path& folder, int digit) {
    Demo demo;
    demo.keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(0.0, 0.0));
    demo.keypad.Get<Piece>().value = digit;
    demo.encoder = adder::Place(rig, kEncoder, folder, pxPoint(0.0, 0.0));
    demo.decoder = adder::Place(rig, kDecoder, folder, pxPoint(0.0, 0.0));
    demo.display = CreatePiece(rig.world, PieceKind::Display, pxPoint(0.0, 0.0));
    if (!demo.encoder || !demo.decoder) {
        return demo;
    }
    for (int bit = 0; bit < 4; ++bit) {
        demo.bits[static_cast<std::size_t>(bit)] = adder::Port(rig, PieceKind::Out, pxPoint(0.0, 0.0), std::format("B{}", bit));
    }
    // Along X, left to right, from the keypad's left end at -800; the lights stand in a column between
    // the encoder and the decoder.
    double x = Beside(rig, demo.keypad, -800.0, 0.0);
    x = Beside(rig, demo.encoder, x, 128.0);
    const double lights = Beside(rig, demo.bits[0], x, 96.0);
    x = Beside(rig, demo.decoder, lights, 96.0);
    Beside(rig, demo.display, x, 128.0);
    for (int key = 0; key <= 9; ++key) {
        adder::Wire(rig, demo.keypad, key, demo.encoder, key);
    }
    const PieceGeometry encoder = *GeometryOf(demo.encoder);
    const double lightX = demo.bits[0].Get<pixie::Transform2D>().position.x;
    for (std::size_t bit = 0; bit < demo.bits.size(); ++bit) {
        crossbar::MoveTo(rig.world, demo.bits[bit], pxPoint(lightX, encoder.outputs[bit].end.y));
        adder::Wire(rig, demo.encoder, static_cast<int>(bit), demo.bits[bit], 0);
        adder::Wire(rig, demo.bits[bit], 0, demo.decoder, static_cast<int>(bit));
    }
    for (int segment = 0; segment < 7; ++segment) {
        adder::Wire(rig, demo.decoder, segment, demo.display, segment);
    }
    return demo;
}

// The segments the display lights, a (bit 0) to g (bit 6).
inline int Segments(Rig& rig, const Demo& demo) {
    const std::vector<bool> inputs = InputsOf(rig.world, demo.display);
    int segments = 0;
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        segments |= inputs[i] ? 1 << i : 0;
    }
    return segments;
}

// The bits the four lights show, B0 (bit 0) to B3.
inline int Bits(const Demo& demo) {
    int bits = 0;
    for (std::size_t i = 0; i < demo.bits.size(); ++i) {
        bits |= OutputOf(demo.bits[i]) ? 1 << i : 0;
    }
    return bits;
}

} // namespace codec
