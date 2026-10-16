#include "Signals.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Wires.hpp"

#include "pixie/PathRenderer.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>

namespace {

void AddMissingState(pixie::World& world) {
    entt::registry& registry = world.Registry();
    std::vector<entt::entity> pieces;
    for (const entt::entity id : registry.view<Piece>(entt::exclude<PieceState>)) {
        pieces.push_back(id);
    }
    for (const entt::entity id : pieces) {
        registry.emplace<PieceState>(id);
    }
    std::vector<entt::entity> wires;
    for (const entt::entity id : registry.view<Wire>(entt::exclude<WireState>)) {
        wires.push_back(id);
    }
    for (const entt::entity id : wires) {
        registry.emplace<WireState>(id);
    }
}

pxColorRgba ColorOf(bool value) {
    return value ? kHigh : kLow;
}

// What `entity`'s outputs are now, from what has arrived at its inputs.
std::vector<bool> OutputsNow(pixie::World& world, pixie::Entity entity, const Piece& piece, const PieceState& state) {
    std::vector<bool> outputs(static_cast<std::size_t>(std::max(OutputCount(piece), 1)), false);
    const auto* inside = entity.TryGet<Inside>();
    switch (piece.kind) {
    case PieceKind::Chip: {
        // Its outputs follow its output ports; its input ports read its inputs again.
        const ChipPorts ports = PortsOf(world, entity);
        for (std::size_t i = 0; i < ports.outputs.size() && i < outputs.size(); ++i) {
            outputs[i] = ports.outputs[i] && OutputOf(ports.outputs[i]);
        }
        for (pixie::Entity port : ports.inputs) {
            if (auto* portState = port ? port.TryGet<PieceState>() : nullptr) {
                portState->dirty = true;
            }
        }
        return outputs;
    }
    case PieceKind::Clock:
        outputs[0] = state.level;
        return outputs;
    case PieceKind::Power:
    case PieceKind::In:
        if (inside != nullptr && inside->port >= 0 && world.Registry().valid(inside->chip)) {
            // One of its chip's inputs.
            const std::vector<bool> chipInputs = InputsOf(world, world.Wrap(inside->chip));
            const auto at = static_cast<std::size_t>(inside->port);
            outputs[0] = at < chipInputs.size() && chipInputs[at];
        } else if (piece.kind == PieceKind::In && WireInto(world, entity, 0)) {
            outputs[0] = InputsOf(world, entity)[0];
        } else {
            outputs[0] = piece.on;
        }
        return outputs;
    default:
        outputs[0] = Evaluate(piece, InputsOf(world, entity));
        return outputs;
    }
}

} // namespace

std::vector<bool> InputsOf(pixie::World& world, pixie::Entity piece) {
    std::vector<bool> inputs(static_cast<std::size_t>(InputCount(piece.Get<Piece>().kind, piece.Get<Piece>().inputs)), false);
    world.Each<const Wire, const WireState>([&](pixie::Entity, const Wire& wire, const WireState& state) {
        if (wire.to == piece.Id() && wire.toPin >= 0 && static_cast<std::size_t>(wire.toPin) < inputs.size()) {
            inputs[static_cast<std::size_t>(wire.toPin)] = state.arrived;
        }
    });
    return inputs;
}

bool OutputOf(pixie::Entity piece, std::size_t index) {
    const auto* state = piece.TryGet<PieceState>();
    return state != nullptr && index < state->outputs.size() && state->outputs[index];
}

SignalEvents StepSignals(pixie::World& world, double delta) {
    SignalEvents events;
    AddMissingState(world);
    entt::registry& registry = world.Registry();

    // Clocks that run flip when their half period is up.
    for (const auto [id, piece, state] : registry.view<const Piece, PieceState>().each()) {
        if (piece.kind != PieceKind::Clock || !piece.on) {
            continue;
        }
        state.elapsed += delta;
        const double period = std::max(piece.period, 1.0 / 64.0);
        if (state.elapsed >= period) {
            state.elapsed = std::fmod(state.elapsed, period);
            state.level = !state.level;
            state.dirty = true;
        }
    }

    // 1. Pieces marked in an earlier step evaluate, from what had arrived before this step.
    std::vector<entt::entity> changed;
    std::vector<std::pair<entt::entity, std::vector<bool>>> updates;
    for (const auto [id, piece, state] : registry.view<const Piece, PieceState>().each()) {
        if (!state.dirty) {
            continue;
        }
        state.dirty = false;
        std::vector<bool> outputs = OutputsNow(world, world.Wrap(id), piece, state);
        if (outputs == state.outputs) {
            continue;
        }
        updates.emplace_back(id, std::move(outputs));
    }
    for (auto& [id, outputs] : updates) {
        auto& state = registry.get<PieceState>(id);
        const Piece& piece = registry.get<Piece>(id);
        const bool wasLit = !state.outputs.empty() && state.outputs[0];
        state.outputs = std::move(outputs);
        changed.push_back(id);
        if (piece.kind == PieceKind::Lamp && state.outputs[0] && !wasLit && !registry.all_of<Inside>(id)) {
            ++events.lampsLit;
        }
    }
    for (const entt::entity id : changed) {
        pixie::Entity piece = world.Wrap(id);
        UpdateLook(piece, OutputOf(piece));
        // An output port's change reaches its chip's output a step later.
        if (const auto* inside = piece.TryGet<Inside>(); inside != nullptr && inside->port >= 0 &&
                                                          IsOutputPort(piece.Get<Piece>().kind) &&
                                                          registry.valid(inside->chip)) {
            if (auto* chipState = registry.try_get<PieceState>(inside->chip)) {
                chipState->dirty = true;
            }
        }
    }
    for (const auto [id, wire, state] : registry.view<const Wire, WireState>().each()) {
        if (std::find(changed.begin(), changed.end(), wire.from) == changed.end()) {
            continue;
        }
        // A change still on its way is overtaken: the input keeps what had arrived until this one does.
        const auto& source = registry.get<PieceState>(wire.from);
        state.sent = wire.fromPin >= 0 && static_cast<std::size_t>(wire.fromPin) < source.outputs.size() &&
                     source.outputs[static_cast<std::size_t>(wire.fromPin)];
        state.front = 0.0;
    }

    // 2. Changes run down their wires, measured in world units; an arrival marks the piece for the next
    // step.
    for (const auto [id, wire, state, path] : registry.view<const Wire, WireState, pixie::Path>().each()) {
        if (state.front < 1.0) {
            const auto* transform = registry.try_get<pixie::Transform2D>(id);
            const double scale = transform != nullptr ? std::abs(transform->scale.x) : 1.0;
            const double length = std::max(pixie::PolylineLength(path.points) * scale, 1.0);
            state.front = std::min(1.0, state.front + delta * kSignalSpeed / length);
            if (state.front >= 1.0) {
                state.arrived = state.sent;
                if (registry.valid(wire.to)) {
                    if (auto* target = registry.try_get<PieceState>(wire.to)) {
                        target->dirty = true;
                    }
                }
            }
        }
        path.fillColor = ColorOf(state.sent);
        path.color = ColorOf(state.arrived);
        path.fill = state.front;
    }
    return events;
}
