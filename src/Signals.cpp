#include "Signals.hpp"

#include "Pieces.hpp"
#include "Wires.hpp"

#include "pixie/PathRenderer.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>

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

bool OutputOf(pixie::Entity piece) {
    const auto* state = piece.TryGet<PieceState>();
    return state != nullptr && state->output;
}

SignalEvents StepSignals(pixie::World& world, double delta) {
    SignalEvents events;
    AddMissingState(world);
    entt::registry& registry = world.Registry();

    // 1. Pieces marked in an earlier step evaluate, from what had arrived before this step.
    std::vector<entt::entity> changed;
    for (const auto [id, piece, state] : registry.view<const Piece, PieceState>().each()) {
        if (!state.dirty) {
            continue;
        }
        state.dirty = false;
        const std::vector<bool> inputs = InputsOf(world, world.Wrap(id));
        const bool output = Evaluate(piece, inputs);
        if (output == state.output) {
            continue;
        }
        state.output = output;
        changed.push_back(id);
        if (piece.kind == PieceKind::Lamp && output) {
            ++events.lampsLit;
        }
    }
    for (const entt::entity id : changed) {
        pixie::Entity piece = world.Wrap(id);
        UpdateLook(piece, OutputOf(piece));
    }
    for (const auto [id, wire, state] : registry.view<const Wire, WireState>().each()) {
        if (std::find(changed.begin(), changed.end(), wire.from) == changed.end()) {
            continue;
        }
        // A change still on its way is overtaken: the input keeps what had arrived until this one does.
        state.sent = registry.get<PieceState>(wire.from).output;
        state.front = 0.0;
    }

    // 2. Changes run down their wires; an arrival marks the piece for the next step.
    for (const auto [id, wire, state, path] : registry.view<const Wire, WireState, pixie::Path>().each()) {
        if (state.front < 1.0) {
            const double length = std::max(pixie::PolylineLength(path.points), 1.0);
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
