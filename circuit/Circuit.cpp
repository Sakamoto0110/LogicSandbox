#include "logic_circuit/Circuit.hpp"

#include "Chips.hpp"
#include "CircuitWorld.hpp"
#include "Library.hpp"
#include "Pieces.hpp"
#include "Signals.hpp"
#include "Wires.hpp"
#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/World.hpp"

#include <cmath>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

namespace logic_circuit {
namespace {

std::optional<EndpointKind> KindOf(pixie::Entity entity, const Piece& piece,
                                   const std::unordered_set<entt::entity>& connectedInputs) {
    const auto* inside = entity.TryGet<Inside>();
    switch (piece.kind) {
    case PieceKind::In:
        if (connectedInputs.contains(entity.Id())) return std::nullopt;
        [[fallthrough]];
    case PieceKind::Power:
        if (inside != nullptr && inside->port >= 0) return std::nullopt;
        return EndpointKind::Switch;
    case PieceKind::Clock: return EndpointKind::Switch;
    case PieceKind::Lamp:
    case PieceKind::Out:
        if (inside != nullptr) return std::nullopt;
        return EndpointKind::Indicator;
    case PieceKind::Button: return EndpointKind::Button;
    case PieceKind::Keypad: return EndpointKind::Keypad;
    case PieceKind::Pinpad: return EndpointKind::Pinpad;
    case PieceKind::Display: return EndpointKind::SevenSegment;
    case PieceKind::Display8: return EndpointKind::NumericDisplay;
    case PieceKind::Probe: return EndpointKind::Probe;
    default: return std::nullopt;
    }
}

std::uint32_t SignalCount(EndpointKind kind, const Piece& piece) {
    switch (kind) {
    case EndpointKind::Indicator: return 1;
    case EndpointKind::SevenSegment:
    case EndpointKind::NumericDisplay:
    case EndpointKind::Probe:
        return static_cast<std::uint32_t>(InputCount(piece.kind, piece.inputs));
    default: return 0;
    }
}

} // namespace

struct Circuit::Impl {
    Impl() {
        pixie::DescribeRuntimeComponents(types);
        DescribeCircuitComponents(types);
    }

    pixie::Entity Find(EndpointId id, EndpointKind kind) const {
        const auto index = Index(id);
        return index && endpoints[*index].kind == kind ? entities[*index] : pixie::Entity{};
    }

    std::optional<std::size_t> Index(EndpointId id) const {
        if (id < firstId || id - firstId >= endpoints.size()) return std::nullopt;
        return static_cast<std::size_t>(id - firstId);
    }

    pixie::ComponentTypes types;
    pixie::World world;
    EndpointId firstId = 1;
    std::vector<Endpoint> endpoints;
    std::vector<pixie::Entity> entities;
};

Circuit::Circuit() : impl_(std::make_unique<Impl>()) {}
Circuit::~Circuit() = default;

LoadResult Circuit::LoadBundle(std::string_view json) {
    auto candidate = std::make_unique<Impl>();
    const auto report = LoadCircuitBundle(candidate->world, candidate->types, json);
    if (!report.ok) return {report.message};
    Publish(std::move(candidate));
    return {};
}

LoadResult Circuit::LoadScene(std::string_view json) {
    auto candidate = std::make_unique<Impl>();
    const auto report = pixie::ReadScene(candidate->world, candidate->types, json);
    if (!report.ok) return {report.error};
    Publish(std::move(candidate));
    return {};
}

void Circuit::Publish(std::unique_ptr<Impl> candidate) {
    PrepareCircuitWorld(candidate->world);
    candidate->firstId = impl_->firstId + impl_->endpoints.size();
    std::unordered_set<entt::entity> connectedInputs;
    candidate->world.Each<const Wire>([&](pixie::Entity, const Wire& wire) {
        if (wire.toPin == 0) connectedInputs.insert(wire.to);
    });
    candidate->world.Each<const Piece>([&](pixie::Entity entity, const Piece& piece) {
        const auto kind = KindOf(entity, piece, connectedInputs);
        if (!kind) return;
        std::string chip;
        if (const auto* inside = entity.TryGet<Inside>()) {
            const auto owner = candidate->world.Wrap(inside->chip);
            if (owner.IsAlive()) {
                if (const auto* info = owner.TryGet<Chip>()) chip = info->name;
            }
        }
        const auto id = candidate->firstId + candidate->endpoints.size();
        std::string label(piece.label.empty() ? DisplayName(piece.kind) : std::string_view(piece.label));
        candidate->endpoints.push_back({id, *kind, SignalCount(*kind, piece), std::move(label), std::move(chip)});
        candidate->entities.push_back(entity);
    });
    impl_ = std::move(candidate);
}

std::span<const Endpoint> Circuit::Endpoints() const {
    return impl_->endpoints;
}

bool Circuit::Step(std::int32_t ticks, double secondsPerTick) {
    if (ticks < 0 || !std::isfinite(secondsPerTick) || secondsPerTick <= 0.0) return false;
    StepSignals(impl_->world, secondsPerTick, ticks);
    return true;
}

bool Circuit::SetSwitch(EndpointId id, bool on) {
    const auto entity = impl_->Find(id, EndpointKind::Switch);
    if (!entity) return false;
    auto& piece = entity.Get<Piece>();
    if (piece.on != on) {
        piece.on = on;
        MarkPieceDirty(entity);
    }
    return true;
}

bool Circuit::SetButtonHeld(EndpointId id, bool held) {
    const auto entity = impl_->Find(id, EndpointKind::Button);
    if (!entity) return false;
    auto* state = entity.TryGet<PieceState>();
    if (state == nullptr && held) state = &entity.Add<PieceState>();
    if (state != nullptr && state->held != held) HoldButton(entity, held);
    return true;
}

bool Circuit::SetKeypadKey(EndpointId id, std::int32_t key) {
    const auto entity = impl_->Find(id, EndpointKind::Keypad);
    if (!entity || key < -1 || key > 9) return false;
    auto& piece = entity.Get<Piece>();
    if (piece.value != key) {
        piece.value = key;
        MarkPieceDirty(entity);
    }
    return true;
}

bool Circuit::PressPinpadKey(EndpointId id, std::int32_t key) {
    static_assert(kPinpadConfirm == ::kPinpadOk && kPinpadClear == ::kPinpadClear);
    const auto entity = impl_->Find(id, EndpointKind::Pinpad);
    if (!entity || key < 0 || key > kPinpadClear) return false;
    return PressPinpad(entity, key);
}

bool Circuit::ReadSignals(EndpointId id, std::span<std::uint8_t> values) const {
    const auto index = impl_->Index(id);
    if (!index) return false;
    const auto& endpoint = impl_->endpoints[*index];
    const auto count = endpoint.signalCount;
    if (count == 0 || values.size() < count) return false;
    const auto entity = impl_->entities[*index];
    if (endpoint.kind == EndpointKind::Indicator) {
        values[0] = OutputOf(entity) ? 1 : 0;
    } else {
        const auto inputs = InputsOf(impl_->world, entity);
        for (std::size_t i = 0; i < count; ++i) {
            values[i] = i < inputs.size() && inputs[i] ? 1 : 0;
        }
    }
    return true;
}

} // namespace logic_circuit
