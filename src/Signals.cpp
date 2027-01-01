#include "Signals.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Wires.hpp"

#include "pixie/render/2d/PathRenderer.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <unordered_map>
#include <tuple>
#include <unordered_set>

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

using InputsReader = std::function<std::vector<bool>(pixie::Entity)>;

// Puts a wire's value on the inputs its lanes reach.
void SpreadLanes(std::vector<bool>& inputs, Lanes lanes, std::uint64_t value) {
    for (int k = 0; k < lanes.count && k < 64; ++k) {
        const int at = lanes.first + k;
        if (at >= 0 && static_cast<std::size_t>(at) < inputs.size()) {
            inputs[static_cast<std::size_t>(at)] = ((value >> k) & 1) != 0;
        }
    }
}

// Whether nothing was left to happen at the end of the last step, kept with the World.
struct CircuitQuiet {
    bool value = true;
};

// What a step keeps with the World so that it looks only at what is active: whether a piece, a wire,
// or a piece's state was made since (their state to add, new pieces to settle), the clocks, buttons,
// pinpads, and probes, and the wires with changes on their way or a look to paint.
struct Activity {
    bool made = true;
    bool specialsStale = true;
    std::vector<entt::entity> specials;
    std::vector<entt::entity> moving;
    // Visible sealed wires replay their computed waves without changing logical wire state.
    std::vector<entt::entity> sealedWires;
    // The sealed chips with output changes on their way.
    std::vector<entt::entity> sealedBusy;
    std::vector<entt::entity> dirty;
    std::unordered_set<entt::entity> queued;
};

// Temporary lists keep their capacity between steps, owned by this World alone.
struct SignalWork {
    std::vector<std::tuple<entt::entity, const Piece*, PieceState*>> specials;
    std::vector<entt::entity> changed;
    std::vector<std::pair<entt::entity, std::vector<bool>>> updates;
    std::vector<entt::entity> evaluating;
    std::vector<entt::entity> stillSealed;
    std::vector<entt::entity> moving;
};

void QueuePiece(Activity& activity, entt::entity id) {
    if (activity.queued.insert(id).second) {
        activity.dirty.push_back(id);
    }
}

// A sealed chip: a chip at the top level, whose content is not stepped wire by wire. When its inputs
// change, or a piece in it is marked, its content runs at once, wave by wave (SettleSealed), and each
// change of its outputs comes out when it would have, kWireTime a wave. Kept with the chip, not saved.
struct Sealed {
    // For each output, the changes on their way: the value, and the time left.
    std::vector<std::deque<std::pair<bool, double>>> coming;
};

struct SealedWireLook {
    std::uint64_t arrived = 0;
    // Value and circuit time until the end of its visual traversal.
    std::deque<std::pair<std::uint64_t, double>> coming;
};

void PaintSealedWire(pixie::Path& path, const SealedWireLook& look, double remainder) {
    std::uint64_t arrived = look.arrived;
    std::uint64_t sent = arrived;
    double front = 1.0;
    for (const auto& [value, remaining] : look.coming) {
        const double left = remaining - remainder;
        if (left <= 1e-9) {
            arrived = value;
            sent = value;
            front = 1.0;
        } else if (left <= kWireTime + 1e-9) {
            sent = value;
            front = std::clamp(1.0 - left / kWireTime, 0.0, 1.0);
        }
    }
    path.color = ColorOf(arrived != 0);
    path.fillColor = ColorOf(sent != 0);
    path.fill = front;
}

void AdvanceSealedWires(entt::registry& registry, Activity& activity, double delta) {
    std::erase_if(activity.sealedWires, [&](entt::entity id) {
        auto* look = registry.valid(id) ? registry.try_get<SealedWireLook>(id) : nullptr;
        auto* path = look != nullptr ? registry.try_get<pixie::Path>(id) : nullptr;
        if (path == nullptr) return true;
        for (auto& change : look->coming) change.second -= delta;
        while (!look->coming.empty() && look->coming.front().second <= 1e-9) {
            look->arrived = look->coming.front().first;
            look->coming.pop_front();
        }
        PaintSealedWire(*path, *look, 0.0);
        return look->coming.empty();
    });
}

void OnMade(entt::registry& registry, entt::entity) {
    if (auto* activity = registry.ctx().find<Activity>()) {
        activity->made = true;
        activity->specialsStale = true;
    }
}

void OnGone(entt::registry& registry, entt::entity) {
    if (auto* activity = registry.ctx().find<Activity>()) {
        activity->specialsStale = true;
    }
}

void OnWireState(entt::registry& registry, entt::entity wire) {
    if (auto* activity = registry.ctx().find<Activity>()) {
        activity->moving.push_back(wire);
    }
}

void OnPieceState(entt::registry& registry, entt::entity id) {
    OnMade(registry, id);
    if (auto* activity = registry.ctx().find<Activity>(); activity != nullptr && registry.get<PieceState>(id).dirty) {
        QueuePiece(*activity, id);
    }
}

Activity& ActivityOf(entt::registry& registry) {
    if (auto* activity = registry.ctx().find<Activity>()) {
        return *activity;
    }
    Activity& activity = registry.ctx().emplace<Activity>();
    // Every wire made before the hooks: its first change to run and its look to paint.
    for (const entt::entity id : registry.view<WireState>()) {
        activity.moving.push_back(id);
    }
    registry.on_construct<Piece>().connect<&OnMade>();
    registry.on_destroy<Piece>().connect<&OnGone>();
    registry.on_construct<Wire>().connect<&OnMade>();
    registry.on_construct<PieceState>().connect<&OnPieceState>();
    registry.on_construct<WireState>().connect<&OnWireState>();
    return activity;
}

// The clocks, buttons, pinpads, and probes, made again after a piece is made or removed.
const std::vector<entt::entity>& Specials(entt::registry& registry, Activity& activity) {
    if (activity.specialsStale) {
        activity.specials.clear();
        for (const auto [id, piece] : registry.view<const Piece>().each()) {
            if (piece.kind == PieceKind::Clock || piece.kind == PieceKind::Button || piece.kind == PieceKind::Pinpad ||
                piece.kind == PieceKind::Probe) {
                activity.specials.push_back(id);
            }
        }
        activity.specialsStale = false;
    }
    return activity.specials;
}

// What `entity`'s outputs are now, from what has arrived at its inputs, as `inputsOf` reads them.
std::vector<bool> OutputsNow(pixie::World& world, pixie::Entity entity, const Piece& piece, const PieceState& state,
                             const InputsReader& inputsOf) {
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
            if (port) {
                MarkPieceDirty(port);
            }
        }
        return outputs;
    }
    case PieceKind::Clock:
    case PieceKind::Button:
        outputs[0] = state.level;
        return outputs;
    case PieceKind::Pinpad:
        return PinpadOutputs(state.key, state.phase);
    case PieceKind::Keypad:
        // One-hot: the pressed key's output alone.
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            outputs[i] = piece.value == static_cast<int>(i);
        }
        return outputs;
    case PieceKind::Pack:
    case PieceKind::Unpack: {
        // Each bit carries across.
        const std::vector<bool> inputs = inputsOf(entity);
        for (std::size_t i = 0; i < outputs.size() && i < inputs.size(); ++i) {
            outputs[i] = inputs[i];
        }
        return outputs;
    }
    case PieceKind::Splitter: {
        // Each channel carries its own input across.
        const std::vector<bool> inputs = inputsOf(entity);
        for (std::size_t i = 0; i < outputs.size() && i < inputs.size(); ++i) {
            outputs[i] = inputs[i];
        }
        return outputs;
    }
    case PieceKind::Power:
    case PieceKind::In:
        if (inside != nullptr && inside->port >= 0 && world.Registry().valid(inside->chip)) {
            // One of its chip's inputs.
            const std::vector<bool> chipInputs = inputsOf(world.Wrap(inside->chip));
            const auto at = static_cast<std::size_t>(inside->port);
            outputs[0] = at < chipInputs.size() && chipInputs[at];
        } else if (piece.kind == PieceKind::In && WireInto(world, entity, 0)) {
            outputs[0] = inputsOf(entity)[0];
        } else {
            outputs[0] = piece.on;
        }
        return outputs;
    default:
        outputs[0] = Evaluate(piece, inputsOf(entity));
        return outputs;
    }
}

// The wires into and out of each piece, so reading a piece's inputs, or sending its change, does not
// look at every wire in the World.
using WiresAt = std::unordered_map<entt::entity, std::vector<entt::entity>>;

// The index kept with the World, made again only after a wire is made, removed, or moved to another
// piece (MarkWiresChanged).
struct WireIndex {
    WiresAt into;
    WiresAt outOf;
    bool stale = true;
};

void MarkStale(entt::registry& registry, entt::entity) {
    if (auto* index = registry.ctx().find<WireIndex>()) {
        index->stale = true;
    }
}

const WireIndex& WireIndexOf(entt::registry& registry) {
    if (!registry.ctx().contains<WireIndex>()) {
        registry.ctx().emplace<WireIndex>();
        registry.on_construct<Wire>().connect<&MarkStale>();
        registry.on_destroy<Wire>().connect<&MarkStale>();
    }
    auto& index = registry.ctx().get<WireIndex>();
    if (index.stale) {
        index.into.clear();
        index.outOf.clear();
        for (const auto [id, wire] : registry.view<const Wire>().each()) {
            index.into[wire.to].push_back(id);
            index.outOf[wire.from].push_back(id);
        }
        index.stale = false;
    }
    return index;
}

std::vector<bool> IndexedInputs(entt::registry& registry, const WiresAt& into, pixie::Entity piece) {
    const Piece& p = piece.Get<Piece>();
    std::vector<bool> inputs(static_cast<std::size_t>(InputCount(p.kind, p.inputs)), false);
    if (const auto found = into.find(piece.Id()); found != into.end()) {
        for (const entt::entity id : found->second) {
            const Wire& wire = registry.get<Wire>(id);
            const auto* state = registry.try_get<WireState>(id);
            if (state != nullptr) {
                SpreadLanes(inputs, InputLanes(p, wire.toPin), state->arrived);
            }
        }
    }
    return inputs;
}

// Settles the pieces that have not evaluated yet (just placed, loaded, pasted, or brought in a chip)
// at once, as if every wire were instant: each evaluates in turn from what its inputs carry, and a
// change reaches the pieces it feeds at once, which evaluate next, depth first. So a circuit starts as it would
// be at rest, its wires lit where high, and a latch in one state or the other instead of both its
// gates flipping together forever. A loop that never settles (an odd ring) is left as it got to, its
// pieces marked to run on; a piece that had evaluated before and is fed a change is marked too.
void SettleNew(pixie::World& world) {
    entt::registry& registry = world.Registry();
    std::deque<entt::entity> queue;
    std::unordered_set<entt::entity> fresh;
    for (const auto [id, piece, state] : registry.view<const Piece, PieceState>().each()) {
        if (state.outputs.empty()) {
            queue.push_back(id);
            fresh.insert(id);
        }
    }
    if (queue.empty()) {
        return;
    }
    const WireIndex& index = WireIndexOf(registry);
    const WiresAt& into = index.into;
    const WiresAt& outOf = index.outOf;
    const InputsReader inputsOf = [&](pixie::Entity piece) { return IndexedInputs(registry, into, piece); };
    std::unordered_set<entt::entity> queued(queue.begin(), queue.end());
    const auto reach = [&](entt::entity id) {
        if (!registry.valid(id)) {
            return;
        }
        if (fresh.contains(id)) {
            if (queued.insert(id).second) {
                queue.push_back(id);
            }
        } else {
            MarkPieceDirty(world.Wrap(id));
        }
    };
    std::size_t budget = 64 * fresh.size() + 1024;
    while (!queue.empty() && budget > 0) {
        --budget;
        // The newest first: a change is followed through before a piece it raced with evaluates.
        const entt::entity id = queue.back();
        queue.pop_back();
        queued.erase(id);
        pixie::Entity piece = world.Wrap(id);
        auto& state = registry.get<PieceState>(id);
        const Piece& p = registry.get<Piece>(id);
        state.dirty = false;
        std::vector<bool> outputs = OutputsNow(world, piece, p, state, inputsOf);
        if (outputs == state.outputs) {
            continue;
        }
        state.outputs = std::move(outputs);
        UpdateLook(piece, OutputOf(piece));
        if (const auto found = outOf.find(id); found != outOf.end()) {
            for (const entt::entity wireId : found->second) {
                const Wire& wire = registry.get<Wire>(wireId);
                auto& wireState = registry.get_or_emplace<WireState>(wireId);
                const std::uint64_t value = LanesValue(state.outputs, OutputLanes(p, wire.fromPin));
                wireState.sent = value;
                wireState.arrived = value;
                wireState.pending.clear();
                wireState.front = 1.0;
                wireState.shown = true;
                if (auto* path = registry.try_get<pixie::Path>(wireId)) {
                    path->color = ColorOf(value != 0);
                    path->fillColor = ColorOf(value != 0);
                    path->fill = 1.0;
                }
                reach(wire.to);
                // A chip's input ports read its inputs.
                if (registry.valid(wire.to) && registry.all_of<Chip>(wire.to)) {
                    for (const pixie::Entity port : PortsOf(world, world.Wrap(wire.to)).inputs) {
                        if (port) {
                            reach(port.Id());
                        }
                    }
                }
            }
        }
        // An output port's chip follows it.
        if (const auto* inside = piece.TryGet<Inside>(); inside != nullptr && inside->port >= 0 && IsOutputPort(p.kind)) {
            reach(inside->chip);
        }
    }
    for (const entt::entity id : queue) {
        MarkPieceDirty(world.Wrap(id));
    }
}

// The chip at the top level that `id` lies in, at any depth; `id` itself when it lies in none.
entt::entity TopChip(entt::registry& registry, entt::entity id) {
    for (int depth = 0; depth < 64; ++depth) {
        const auto* inside = registry.valid(id) ? registry.try_get<Inside>(id) : nullptr;
        if (inside == nullptr || !registry.valid(inside->chip)) {
            return id;
        }
        id = inside->chip;
    }
    return id;
}

// Runs the content of the sealed chip `top` from `seeds` on, in waves, at once. A gate, or any piece
// that does something, takes a wave: in each wave the pieces reached evaluate from what came before
// it, and their changes reach what they feed. What only routes signals (a relay, a splitter, a bus's
// pack or unpack, a port, a chip inside's pins) passes a change on within the same wave: inside a
// sealed chip a wire takes no time, a piece does. So it runs as its gates would, kWireTime each,
// without stepping or drawing it. Returns each change of `top`'s output ports: the output, its new
// value, and the wave it came in. Waves past kMostWaves are left marked, to run on in the next step.
struct OutputChange {
    std::size_t output = 0;
    bool value = false;
    int wave = 0;
};

constexpr int kMostWaves = 100000;

bool PassesAtOnce(PieceKind kind) {
    return RoutesOnly(kind) || kind == PieceKind::In || kind == PieceKind::Out || kind == PieceKind::Chip;
}

std::vector<OutputChange> SettleSealed(pixie::World& world, entt::entity top, const std::vector<entt::entity>& seeds) {
    entt::registry& registry = world.Registry();
    const WireIndex& index = WireIndexOf(registry);
    const WiresAt& outOf = index.outOf;
    const InputsReader inputsOf = [&](pixie::Entity piece) { return IndexedInputs(registry, index.into, piece); };
    std::vector<OutputChange> changes;
    std::vector<entt::entity> wave;
    std::unordered_set<entt::entity> inWave;
    std::vector<entt::entity> next;
    std::unordered_set<entt::entity> inNext;
    const auto inside = [&](entt::entity id) { return registry.valid(id) && registry.all_of<Inside, PieceState>(id); };
    for (const entt::entity id : seeds) {
        if (inside(id) && inWave.insert(id).second) {
            wave.push_back(id);
        }
    }
    // What `id`'s outputs are now.
    const auto evaluate = [&](entt::entity id) {
        pixie::Entity piece = world.Wrap(id);
        auto& state = registry.get<PieceState>(id);
        const Piece& p = registry.get<Piece>(id);
        state.dirty = false;
        if (p.kind != PieceKind::Chip) {
            return OutputsNow(world, piece, p, state, inputsOf);
        }
        // A chip inside: its outputs are its output ports'.
        const ChipPorts ports = PortsOf(world, piece);
        std::vector<bool> outputs(static_cast<std::size_t>(std::max(OutputCount(p), 1)), false);
        for (std::size_t i = 0; i < ports.outputs.size() && i < outputs.size(); ++i) {
            outputs[i] = ports.outputs[i] && OutputOf(ports.outputs[i]);
        }
        return outputs;
    };
    int count = 0;
    // Sets `id`'s new outputs and passes them on: to what passes at once, now (`now`), to the rest in
    // the next wave.
    std::vector<entt::entity> now;
    const auto reach = [&](entt::entity id) {
        if (!inside(id)) {
            return;
        }
        if (PassesAtOnce(registry.get<Piece>(id).kind)) {
            now.push_back(id);
        } else if (inNext.insert(id).second) {
            next.push_back(id);
        }
    };
    const auto apply = [&](entt::entity id, std::vector<bool> outputs) {
        pixie::Entity piece = world.Wrap(id);
        auto& state = registry.get<PieceState>(id);
        const Piece& p = registry.get<Piece>(id);
        state.outputs = std::move(outputs);
        UpdateLook(piece, OutputOf(piece));
        if (const auto found = outOf.find(id); found != outOf.end()) {
            for (const entt::entity wireId : found->second) {
                const Wire& wire = registry.get<Wire>(wireId);
                auto& wireState = registry.get_or_emplace<WireState>(wireId);
                const std::uint64_t value = LanesValue(state.outputs, OutputLanes(p, wire.fromPin));
                if (wireState.arrived == value && wireState.pending.empty()) {
                    continue;
                }
                // The sealed evaluator computes future values immediately. Keep its logical state
                // intact, but replay visible wires at the wave's time instead of painting the end.
                if (OnView(world.Wrap(wireId))) {
                    auto& look = registry.get_or_emplace<SealedWireLook>(wireId);
                    if (look.coming.empty()) {
                        look.arrived = wireState.arrived;
                        ActivityOf(registry).sealedWires.push_back(wireId);
                    }
                    const double remaining = std::max((count + 1) * kWireTime,
                        look.coming.empty() ? 0.0 : look.coming.back().second);
                    look.coming.push_back({value, remaining});
                }
                wireState.sent = value;
                wireState.arrived = value;
                wireState.pending.clear();
                wireState.front = 1.0;
                wireState.shown = true;
                if (auto* path = registry.try_get<pixie::Path>(wireId)) {
                    path->color = ColorOf(value != 0);
                    path->fillColor = ColorOf(value != 0);
                    path->fill = 1.0;
                    if (const auto* look = registry.try_get<SealedWireLook>(wireId); look != nullptr && !look->coming.empty()) {
                        PaintSealedWire(*path, *look, 0.0);
                    }
                }
                reach(wire.to);
                // A chip's input ports read its inputs.
                if (registry.valid(wire.to) && registry.all_of<Chip>(wire.to)) {
                    for (const pixie::Entity port : PortsOf(world, world.Wrap(wire.to)).inputs) {
                        if (port) {
                            reach(port.Id());
                        }
                    }
                }
            }
        }
        // An output port's chip follows it; the sealed chip's own outputs leave it.
        if (const auto* in = piece.TryGet<Inside>(); in != nullptr && in->port >= 0 && IsOutputPort(p.kind)) {
            if (in->chip == top) {
                changes.push_back({static_cast<std::size_t>(in->port), OutputOf(piece), count});
            } else {
                reach(in->chip);
            }
        }
    };
    // What passes at once, until nothing more does in this wave (a ring of such pieces stops).
    const auto passOn = [&]() {
        std::size_t budget = 1u << 20;
        while (!now.empty() && budget-- > 0) {
            const entt::entity id = now.back();
            now.pop_back();
            std::vector<bool> outputs = evaluate(id);
            if (outputs != registry.get<PieceState>(id).outputs) {
                apply(id, std::move(outputs));
            }
        }
        now.clear();
    };
    for (; !wave.empty() && count < kMostWaves; ++count) {
        // Every piece of the wave evaluates from what had come before it.
        std::vector<std::pair<entt::entity, std::vector<bool>>> updates;
        for (const entt::entity id : wave) {
            if (PassesAtOnce(registry.get<Piece>(id).kind)) {
                now.push_back(id);
                continue;
            }
            std::vector<bool> outputs = evaluate(id);
            if (outputs != registry.get<PieceState>(id).outputs) {
                updates.emplace_back(id, std::move(outputs));
            }
        }
        // Seeds that only route pass on first, then the wave's changes, each passing on at once.
        passOn();
        for (auto& [id, outputs] : updates) {
            apply(id, std::move(outputs));
            passOn();
        }
        wave = std::move(next);
        inWave = std::move(inNext);
        next.clear();
        inNext.clear();
    }
    for (const entt::entity id : wave) {
        MarkPieceDirty(world.Wrap(id));
    }
    return changes;
}

} // namespace

void MarkPieceDirty(pixie::Entity piece) {
    if (!piece) {
        return;
    }
    if (auto* state = piece.TryGet<PieceState>()) {
        state->dirty = true;
        if (auto* activity = piece.GetWorld().Registry().ctx().find<Activity>()) {
            QueuePiece(*activity, piece.Id());
        }
    }
}

bool ChipsSettled(pixie::World& world) {
    const auto* activity = world.Registry().ctx().find<Activity>();
    if (activity == nullptr) {
        return true;
    }
    for (const entt::entity id : activity->sealedBusy) {
        if (const auto* sealed = world.Registry().valid(id) ? world.Registry().try_get<Sealed>(id) : nullptr) {
            for (const auto& changes : sealed->coming) {
                if (!changes.empty()) {
                    return false;
                }
            }
        }
    }
    return true;
}

void MarkWiresChanged(pixie::World& world) {
    MarkStale(world.Registry(), entt::null);
}

std::vector<bool> InputsOf(pixie::World& world, pixie::Entity piece) {
    entt::registry& registry = world.Registry();
    return IndexedInputs(registry, WireIndexOf(registry).into, piece);
}

std::vector<bool> ArrivedAtPins(pixie::World& world, pixie::Entity piece) {
    entt::registry& registry = world.Registry();
    std::vector<bool> pins;
    const WiresAt& into = WireIndexOf(registry).into;
    if (const auto found = into.find(piece.Id()); found != into.end()) {
        for (const entt::entity id : found->second) {
            const Wire& wire = registry.get<Wire>(id);
            const auto* state = registry.try_get<WireState>(id);
            if (state == nullptr || wire.toPin < 0) {
                continue;
            }
            if (pins.size() <= static_cast<std::size_t>(wire.toPin)) {
                pins.resize(static_cast<std::size_t>(wire.toPin) + 1, false);
            }
            pins[static_cast<std::size_t>(wire.toPin)] = state->arrived != 0;
        }
    }
    return pins;
}

bool OutputOf(pixie::Entity piece, std::size_t index) {
    const auto* state = piece.TryGet<PieceState>();
    return state != nullptr && index < state->outputs.size() && state->outputs[index];
}

namespace {

SignalEvents StepSignal(pixie::World& world, double delta, bool readDirtyFlags) {
    SignalEvents events;
    entt::registry& registry = world.Registry();
    Activity& activity = ActivityOf(registry);
    AdvanceSealedWires(registry, activity, delta);
    auto& work = registry.ctx().contains<SignalWork>() ? registry.ctx().get<SignalWork>() : registry.ctx().emplace<SignalWork>();
    // New pieces and wires get their state, and new pieces settle at once.
    if (activity.made) {
        activity.made = false;
        AddMissingState(world);
        SettleNew(world);
    }
    // The clocks, buttons, pinpads, and probes, alive and with their state.
    auto& specials = work.specials;
    specials.clear();
    for (const entt::entity id : Specials(registry, activity)) {
        const auto* piece = registry.valid(id) ? registry.try_get<Piece>(id) : nullptr;
        auto* state = piece != nullptr ? registry.try_get<PieceState>(id) : nullptr;
        if (state != nullptr) {
            specials.emplace_back(id, piece, state);
        }
    }

    // Clocks that run flip when their half period is up.
    for (const auto& [id, p, s] : specials) {
        const Piece& piece = *p;
        PieceState& state = *s;
        if (piece.kind != PieceKind::Clock || !piece.on) {
            continue;
        }
        state.elapsed += delta;
        const double period = std::max(piece.period, 1.0 / 64.0);
        if (state.elapsed >= period) {
            state.elapsed = std::fmod(state.elapsed, period);
            state.level = !state.level;
            MarkPieceDirty(world.Wrap(id));
        }
    }

    // A button let go falls once its pulse has lasted kButtonHold and nothing was left to happen at the
    // end of the last step, or kPressWait is up.
    auto& quiet = registry.ctx().contains<CircuitQuiet>() ? registry.ctx().get<CircuitQuiet>() : registry.ctx().emplace<CircuitQuiet>();
    // Whether nothing was left to happen and no button is up or has just fallen: one change at a time
    // from what waits for the circuit, so a press never races a button, even in a sealed chip, which
    // settles a button's rise at once, well within its pulse.
    bool calm = quiet.value;
    for (const auto& [id, p, s] : specials) {
        const Piece& piece = *p;
        PieceState& state = *s;
        if (piece.kind != PieceKind::Button || !state.level) {
            continue;
        }
        state.elapsed += delta;
        if (!state.held && state.elapsed >= kButtonHold && (quiet.value || state.elapsed >= kPressWait)) {
            state.level = false;
            MarkPieceDirty(world.Wrap(id));
        }
        calm = false;
    }

    // A pinpad moves on to its press's next step, or to the next press, once nothing was left to happen
    // at the end of the last step and no button fell in this one, or kPressWait is up.
    for (const auto& [id, p, s] : specials) {
        const Piece& piece = *p;
        PieceState& state = *s;
        if (piece.kind != PieceKind::Pinpad) {
            continue;
        }
        if (state.phase == 0) {
            if (!state.presses.empty() && calm) {
                state.key = state.presses.front();
                state.presses.pop_front();
                state.phase = 1;
                state.elapsed = 0.0;
                MarkPieceDirty(world.Wrap(id));
            }
            continue;
        }
        state.elapsed += delta;
        if (calm || state.elapsed >= kPressWait) {
            state.phase = state.phase >= PinpadSteps(state.key) ? 0 : state.phase + 1;
            if (state.phase == 0) {
                state.key = -1;
            }
            state.elapsed = 0.0;
            MarkPieceDirty(world.Wrap(id));
        }
    }

    // 1. Pieces marked in an earlier step evaluate, from what had arrived before this step.
    const WireIndex& index = WireIndexOf(registry);
    const WiresAt& into = index.into;
    const InputsReader readInputs = [&](pixie::Entity e) { return IndexedInputs(registry, into, e); };
    auto& changed = work.changed;
    auto& updates = work.updates;
    changed.clear();
    updates.clear();
    // Whether this step leaves a piece to evaluate in the next: a chip that evaluated marks its input
    // ports, an output port's change its chip, an arrival its piece.
    bool busy = false;
    // A sealed chip's changes on their way come out once their time is up.
    {
        auto& still = work.stillSealed;
        still.clear();
        for (const entt::entity id : activity.sealedBusy) {
            auto* sealed = registry.valid(id) ? registry.try_get<Sealed>(id) : nullptr;
            auto* state = sealed != nullptr ? registry.try_get<PieceState>(id) : nullptr;
            if (state == nullptr) {
                continue;
            }
            std::vector<bool> outputs = state->outputs;
            bool waiting = false;
            for (std::size_t j = 0; j < sealed->coming.size(); ++j) {
                auto& changes = sealed->coming[j];
                for (auto& change : changes) {
                    change.second -= delta;
                }
                while (!changes.empty() && changes.front().second <= 1e-9) {
                    if (j < outputs.size()) {
                        outputs[j] = changes.front().first;
                    }
                    changes.pop_front();
                }
                waiting = waiting || !changes.empty();
            }
            if (outputs != state->outputs) {
                updates.emplace_back(id, std::move(outputs));
            }
            if (waiting && (still.empty() || still.back() != id)) {
                still.push_back(id);
            }
        }
        activity.sealedBusy.swap(still);
    }
    // Pieces marked inside a sealed chip, and sealed chips whose inputs changed, settle their content.
    std::unordered_map<entt::entity, std::vector<entt::entity>> seeds;
    const auto pieces = registry.view<const Piece, PieceState>();
    // Keep direct dirty-flag writers compatible, including callers that step once at a time.
    if (readDirtyFlags) {
        for (const auto [id, piece, state] : pieces.each()) {
            if (state.dirty) {
                QueuePiece(activity, id);
            }
        }
    }
    auto& evaluating = work.evaluating;
    evaluating.clear();
    evaluating.swap(activity.dirty);
    activity.queued.clear();
    std::erase_if(evaluating, [&](entt::entity id) {
        return !pieces.contains(id) || !registry.get<PieceState>(id).dirty;
    });
    // Match the original view order even after component removal or storage reordering. This also
    // preserves seed insertion order for sealed chips, whose wave traversal stays unchanged.
    const auto* order = pieces.handle();
    std::sort(evaluating.begin(), evaluating.end(), [&](entt::entity a, entt::entity b) {
        return order->index(a) > order->index(b);
    });
    for (const entt::entity id : evaluating) {
        const Piece& piece = registry.get<Piece>(id);
        PieceState& state = registry.get<PieceState>(id);
        state.dirty = false;
        if (registry.all_of<Inside>(id)) {
            seeds[TopChip(registry, id)].push_back(id);
            continue;
        }
        if (piece.kind == PieceKind::Chip) {
            std::vector<entt::entity>& from = seeds[id];
            for (const pixie::Entity port : PortsOf(world, world.Wrap(id)).inputs) {
                if (port) {
                    from.push_back(port.Id());
                }
            }
            continue;
        }
        std::vector<bool> outputs = OutputsNow(world, world.Wrap(id), piece, state, readInputs);
        if (outputs == state.outputs) {
            continue;
        }
        updates.emplace_back(id, std::move(outputs));
    }
    for (const auto& [top, from] : seeds) {
        if (!registry.valid(top) || !registry.all_of<Chip, PieceState>(top)) {
            continue;
        }
        const std::vector<OutputChange> came = SettleSealed(world, top, from);
        auto& sealed = registry.get_or_emplace<Sealed>(top);
        // Each change of an output sets off to come out when it would have: a wire to the output port
        // a wave, and one more out of the pin; never before one already on its way.
        bool sent = false;
        for (const OutputChange& change : came) {
            if (sealed.coming.size() <= change.output) {
                sealed.coming.resize(change.output + 1);
            }
            auto& coming = sealed.coming[change.output];
            const double at = std::max((change.wave + 1) * kWireTime, coming.empty() ? 0.0 : coming.back().second);
            coming.push_back({change.value, at});
            sent = true;
        }
        if (sent && std::find(activity.sealedBusy.begin(), activity.sealedBusy.end(), top) == activity.sealedBusy.end()) {
            activity.sealedBusy.push_back(top);
        }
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
        // (A chip's outputs follow its output ports through its delays: see Sealed.)
    }
    for (const entt::entity from : changed) {
        const auto found = index.outOf.find(from);
        if (found == index.outOf.end()) {
            continue;
        }
        const auto& source = registry.get<PieceState>(from);
        const Piece& piece = registry.get<Piece>(from);
        for (const entt::entity id : found->second) {
            auto* state = registry.try_get<WireState>(id);
            if (state == nullptr) {
                continue;
            }
            // A new change follows those still on their way; a piece whose other output changed sends none.
            const std::uint64_t value = LanesValue(source.outputs, OutputLanes(piece, registry.get<Wire>(id).fromPin));
            const std::uint64_t last = state->pending.empty() ? state->arrived : state->pending.back().value;
            if (value == last) {
                continue;
            }
            state->sent = value;
            state->front = 0.0;
            state->pending.push_back({value, 0.0});
            activity.moving.push_back(id);
        }
    }

    // 2. Changes run down their wires, each wire in kWireTime; an arrival marks the piece for the next
    // step. Only the wires with a change on its way, or a look to paint, are looked at.
    auto& moving = work.moving;
    moving.clear();
    moving.swap(activity.moving);
    std::sort(moving.begin(), moving.end());
    moving.erase(std::unique(moving.begin(), moving.end()), moving.end());
    bool travelling = false;
    for (const entt::entity id : moving) {
        if (!registry.valid(id)) {
            continue;
        }
        const auto* w = registry.try_get<Wire>(id);
        auto* st = registry.try_get<WireState>(id);
        auto* pa = registry.try_get<pixie::Path>(id);
        if (w == nullptr || st == nullptr || pa == nullptr) {
            continue;
        }
        const Wire& wire = *w;
        WireState& state = *st;
        pixie::Path& path = *pa;
        if (!state.pending.empty()) {
            for (WireState::Change& change : state.pending) {
                // Snapped to the end within a hair, so kWireTime / delta steps are enough.
                change.at = change.at + delta / kWireTime >= 1.0 - 1e-9 ? 1.0 : change.at + delta / kWireTime;
            }
            bool arrived = false;
            while (!state.pending.empty() && state.pending.front().at >= 1.0) {
                state.arrived = state.pending.front().value;
                state.pending.pop_front();
                arrived = true;
            }
            state.front = state.pending.empty() ? 1.0 : state.pending.back().at;
            if (arrived && registry.valid(wire.to)) {
                if (registry.all_of<PieceState>(wire.to)) {
                    MarkPieceDirty(world.Wrap(wire.to));
                    busy = true;
                }
            }
        } else if (state.shown) {
            // Nothing on its way, and its Path already shows it.
            continue;
        }
        path.fillColor = ColorOf(state.sent != 0);
        path.color = ColorOf(state.arrived != 0);
        path.fill = state.front;
        state.shown = state.pending.empty();
        if (!state.pending.empty()) {
            activity.moving.push_back(id);
            travelling = true;
        }
    }

    // Whether anything is left to happen: a piece to evaluate, or a change on its way, on a wire or
    // through a sealed chip.
    quiet.value = !busy && !travelling && activity.sealedBusy.empty();

    // Probes keep what has arrived at their inputs, a step at a time.
    for (const auto& [id, p, s] : specials) {
        PieceState& state = *s;
        if (p->kind != PieceKind::Probe) {
            continue;
        }
        const std::vector<bool> inputs = IndexedInputs(registry, into, world.Wrap(id));
        std::uint8_t bits = 0;
        for (std::size_t i = 0; i < inputs.size() && i < 8; ++i) {
            bits |= inputs[i] ? static_cast<std::uint8_t>(1u << i) : 0;
        }
        state.trace.push_back(bits);
        while (state.trace.size() > kProbeSteps) {
            state.trace.pop_front();
        }
    }
    return events;
}

} // namespace

void PresentSignals(pixie::World& world, double remainder) {
    auto& registry = world.Registry();
    auto* activity = registry.ctx().find<Activity>();
    if (activity == nullptr) return;
    for (const entt::entity id : activity->sealedWires) {
        if (!registry.valid(id)) continue;
        const auto* look = registry.try_get<SealedWireLook>(id);
        auto* path = registry.try_get<pixie::Path>(id);
        if (look != nullptr && path != nullptr) PaintSealedWire(*path, *look, std::max(0.0, remainder));
    }
    for (const entt::entity id : activity->moving) {
        if (!registry.valid(id)) continue;
        const auto* state = registry.try_get<WireState>(id);
        auto* path = registry.try_get<pixie::Path>(id);
        if (state == nullptr || path == nullptr || state->pending.empty()) continue;
        path->fill = std::clamp(state->front + std::max(0.0, remainder) / kWireTime, 0.0, 1.0);
    }
}

SignalEvents StepSignals(pixie::World& world, double delta) {
    return StepSignal(world, delta, true);
}

SignalEvents StepSignals(pixie::World& world, double delta, int steps) {
    SignalEvents events;
    for (int i = 0; i < steps; ++i) {
        events.lampsLit += StepSignal(world, delta, i == 0).lampsLit;
    }
    return events;
}
