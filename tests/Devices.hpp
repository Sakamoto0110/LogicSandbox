#pragma once

// The devices' demo: a keypad whose ten outputs light ten Out ports, one at a time; a seven-segment
// display driven by seven switches, set to show 3; and a splitter carrying two signals across each
// other. Used by logic-tests --write-saves and --write-devices.

#include "Rig.hpp"

#include <format>
#include <vector>

namespace devices {

inline void BuildDemo(Rig& rig) {
    // The keypad, key 5 pressed, each output into an Out port labelled with its digit.
    const pixie::Entity keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(-320.0, 0.0));
    keypad.Get<Piece>().value = 5;
    const PieceGeometry keys = *GeometryOf(keypad);
    for (std::size_t digit = 0; digit < keys.outputs.size(); ++digit) {
        const pixie::Entity out = CreatePiece(rig.world, PieceKind::Out, pxPoint(-160.0, keys.outputs[digit].end.y));
        out.Get<Piece>().label = std::format("{}", digit);
        CreateWire(rig.world, keypad, out, 0, {}, static_cast<int>(digit));
    }

    // The display, with a switch on each segment: a, b, c, d, and g on make a 3.
    const pixie::Entity display = CreatePiece(rig.world, PieceKind::Display, pxPoint(176.0, -64.0));
    const PieceGeometry segments = *GeometryOf(display);
    constexpr bool kThree[7] = {true, true, true, true, false, false, true};
    for (std::size_t i = 0; i < segments.inputs.size(); ++i) {
        const pixie::Entity in = CreatePiece(rig.world, PieceKind::In, pxPoint(48.0, segments.inputs[i].end.y));
        in.Get<Piece>().label = std::string(1, static_cast<char>('a' + i));
        in.Get<Piece>().on = kThree[i];
        CreateWire(rig.world, in, display, static_cast<int>(i), {});
    }

    // The splitter: a source across it into one lamp, another down through it into another.
    const pixie::Entity splitter = CreatePiece(rig.world, PieceKind::Splitter, pxPoint(176.0, 224.0));
    const pixie::Entity across = CreatePiece(rig.world, PieceKind::Power, pxPoint(32.0, 224.0));
    const pixie::Entity down = CreatePiece(rig.world, PieceKind::Power, pxPoint(176.0, 128.0));
    down.Get<pixie::Transform2D>().rotation = 1.5707963267948966;
    const pixie::Entity right = CreatePiece(rig.world, PieceKind::Lamp, pxPoint(320.0, 192.0));
    const pixie::Entity below = CreatePiece(rig.world, PieceKind::Lamp, pxPoint(176.0, 352.0));
    CreateWire(rig.world, across, splitter, 0, {});
    CreateWire(rig.world, down, splitter, 1, {});
    CreateWire(rig.world, splitter, right, 0, {}, 0);
    CreateWire(rig.world, splitter, below, 0, {}, 1);
}

// The bus demo: eight switches (set to 178) into a pack, its bus fanning out to two unpacks, each one's
// bits on eight lights. Returns the switches.
inline std::vector<pixie::Entity> BuildBusDemo(Rig& rig) {
    const pixie::Entity pack = CreatePiece(rig.world, PieceKind::Pack, pxPoint(0.0, 0.0));
    const pixie::Entity first = CreatePiece(rig.world, PieceKind::Unpack, pxPoint(320.0, -176.0));
    const pixie::Entity second = CreatePiece(rig.world, PieceKind::Unpack, pxPoint(320.0, 176.0));
    constexpr int kValue = 0b10110010;
    std::vector<pixie::Entity> switches;
    const PieceGeometry packPins = *GeometryOf(pack);
    for (int bit = 0; bit < 8; ++bit) {
        const pxPoint pin = packPins.inputs[static_cast<std::size_t>(bit)].end;
        const pixie::Entity in = CreatePiece(rig.world, PieceKind::In, pxPoint(pin.x - 96.0, pin.y));
        in.Get<Piece>().label = std::format("I{}", bit);
        in.Get<Piece>().on = ((kValue >> bit) & 1) != 0;
        CreateWire(rig.world, in, pack, bit, {});
        switches.push_back(in);
    }
    for (const pixie::Entity unpack : {first, second}) {
        const PieceGeometry pins = *GeometryOf(unpack);
        for (int bit = 0; bit < 8; ++bit) {
            const pxPoint pin = pins.outputs[static_cast<std::size_t>(bit)].end;
            const pixie::Entity out = CreatePiece(rig.world, PieceKind::Out, pxPoint(pin.x + 96.0, pin.y));
            out.Get<Piece>().label = std::format("O{}", bit);
            CreateWire(rig.world, unpack, out, 0, {}, bit);
        }
    }
    const Pin out = *GeometryOf(pack)->Output();
    CreateWire(rig.world, pack, first, 0, {pxPoint(out.end.x + 48.0, -176.0)}, 0);
    CreateWire(rig.world, pack, second, 0, {pxPoint(out.end.x + 48.0, 176.0)}, 0);
    return switches;
}

} // namespace devices
