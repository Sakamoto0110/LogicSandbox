#include "Practice.hpp"
#include "Chips.hpp"
#include "Wires.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <format>

namespace {
using K = PieceKind;
using E = pixie::Entity;

bool InitialBit(std::string_view name, std::string_view pin) {
    if (name == "instruction decoder" || name == "instruction field extractor" || name == "operand decoder")
        return pin == "I0" || pin == "I1" || pin == "I5";  // 0x23, ADDI 3
    if (name == "instruction fetch unit" || name == "microcode sequencer" || name == "microprogram counter")
        return pin == "EN";
    if (name == "teaching cpu") return pin == "D0" || pin == "D1" || pin == "D5";
    if (name == "control unit") return pin == "VALID" || pin == "OP1";
    if (name == "branch controller") return pin == "VALID" || pin == "OP1" || pin == "OP3";
    if (name == "hazard detection unit") return pin == "VALID" || pin == "LOAD" || pin == "USEA";
    if (name == "branch predictor") return pin == "TRAIN" || pin == "TAKEN";
    if (name == "interrupt controller") return pin == "IE";
    if (name == "fpu") return pin == "A0" || pin == "A1" || pin == "B2" || pin == "MUL";
    if (name == "alu" || name == "divider 4" || name == "integer division unit" ||
        name == "condition code unit" || name == "simd" || name == "vpu")
        return pin == "A0" || pin == "A2" || pin == "B1";
    if (name == "multiplier 2" || name == "mac") return pin == "A0" || pin == "A1" || pin == "B1";
    if (name == "tri-state buffer") return pin == "D";
    return false;
}

// Outside wires spread first, then the next pair, so separate signals have separate vertical runs.
double Lane(int i, int count, double halfWidth) {
    const auto index = std::min(i, count - 1 - i);
    return halfWidth + 56.0 + index * std::min(22.0, 232.0 / std::max(count, 1));
}

double Centered(int i, int count) {
    const double pitch = count > 16 ? 36 : count > 7 ? 48 : count > 4 ? 64 : 88;
    return (i - (count - 1) * 0.5) * pitch;
}
}

SaveReport OpenPractice(pixie::World& world, const pixie::ComponentTypes& types, const CatalogEntry& entry,
                        std::vector<E>& added) {
    if (!entry.practice || (entry.primitive && !IsGate(*entry.primitive))) return {false, "Choose a gate or a chip."};
    std::vector<E> previous;
    world.Each<const Piece>([&](E e, const Piece&) { previous.push_back(e); });
    world.Each<const Wire>([&](E e, const Wire&) { previous.push_back(e); });

    E part;
    std::vector<std::string> inputs, outputs;
    double halfWidth = 52;
    if (entry.primitive) {
        part = CreatePiece(world, *entry.primitive, {0, 0});
        for (int i = 0; i < InputPins(part.Get<Piece>()); ++i)
            inputs.push_back(std::string(1, static_cast<char>('A' + i)));
        outputs.emplace_back("Y");
    } else {
        const auto placed = PlaceTemplate(world, types, entry.File(), {0, 0});
        if (placed.empty()) return {false, std::format("Could not open the {} circuit.", entry.title)};
        part = placed.front();
        const auto ports = PortsOf(world, part);
        for (const auto p : ports.inputs) inputs.push_back(p.Get<Piece>().label);
        for (const auto p : ports.outputs) outputs.push_back(p.Get<Piece>().label);
        halfWidth = std::max(116.0, entry.circuit.size() * 4.8 + 26.0);
        ResizeChip(world, part, halfWidth * 2, 72.0 + 24.0 * std::max(inputs.size(), outputs.size()));
    }
    for (auto e : previous) if (e.IsAlive()) e.Destroy();
    added = {part};
    const auto geometry = GeometryOf(part);
    const auto in = static_cast<int>(inputs.size()), out = static_cast<int>(outputs.size());
    for (int i = 0; i < in; ++i) {
        const bool button = inputs[i] == "CLK" || inputs[i] == "CLR";
        const double y = Centered(i, in);
        // The two momentary buttons have captions below them and need more room than switches.
        const double x = -halfWidth - 238 - (button && inputs[i] == "CLK" ? 74 : 0);
        auto port = CreatePiece(world, button ? K::Button : K::In, {x, y});
        port.Get<Piece>().label = inputs[i];
        if (!button) port.Get<Piece>().on = InitialBit(entry.circuit, inputs[i]);
        const auto bend = -Lane(i, in, halfWidth);
        added.push_back(port);
        added.push_back(CreateWire(world, port, part, i, {{bend, y}, {bend, geometry->inputs[i].end.y}}, 0));
    }
    for (int i = 0; i < out; ++i) {
        const double y = Centered(i, out), bend = Lane(i, out, halfWidth);
        auto port = CreatePiece(world, K::Out, {halfWidth + 238, y});
        port.Get<Piece>().label = outputs[i];
        added.push_back(port);
        added.push_back(CreateWire(world, part, port, 0, {{bend, geometry->outputs[i].end.y}, {bend, y}}, i));
    }
    return {true, {}};
}
