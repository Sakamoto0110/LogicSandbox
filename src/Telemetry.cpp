#include "Telemetry.hpp"
#include "Chips.hpp"
#include "Signals.hpp"
#include "Wires.hpp"
#include "pixie/runtime/World.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include <algorithm>
#include <format>

CircuitTelemetry::CircuitTelemetry(pixie::Telemetry& metrics)
    : simulationMetric(metrics.RegisterTiming("circuit.simulation")),
      updateMetric(metrics.RegisterTiming("circuit.update")),
      overlayMetric(metrics.RegisterTiming("circuit.overlay")),
      observerMetric(metrics.RegisterTiming("circuit.observer")),
      stepMetric(metrics.RegisterCounter("circuit.collected_steps","steps")),
      gauges{metrics.RegisterGauge("circuit.pieces","pieces"),metrics.RegisterGauge("circuit.wires","wires"),
             metrics.RegisterGauge("circuit.chips","chips"),metrics.RegisterGauge("circuit.dirty","pieces"),
             metrics.RegisterGauge("circuit.moving","wires"),metrics.RegisterGauge("circuit.pending","events"),
             metrics.RegisterGauge("circuit.depth","levels"),metrics.RegisterGauge("circuit.batch","steps"),
             metrics.RegisterGauge("circuit.time","s")},
      simulation(metrics.Timing(simulationMetric)),update(metrics.Timing(updateMetric)),
      overlay(metrics.Timing(overlayMetric)),observer(metrics.Timing(observerMetric)) {}

CircuitTelemetry& TelemetryOf(pixie::World& world) {
    auto& context = world.Registry().ctx();
    if (auto* state = context.find<CircuitTelemetry>()) return *state;
    return context.emplace<CircuitTelemetry>(world.GetTelemetry());
}

void SampleTelemetry(pixie::World& world) {
    auto& t = TelemetryOf(world);
    pixie::TelemetryScope timer(world.GetTelemetry(),t.observerMetric);
    t.pieces = t.wires = t.chips = t.dirty = t.moving = t.pending = t.depth = 0;
    world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++t.pieces; });
    world.Each<const Wire>([&](pixie::Entity, const Wire&) { ++t.wires; });
    world.Each<const Chip>([&](pixie::Entity chip, const Chip&) {
        ++t.chips;
        std::size_t depth = 1;
        // A bounded traversal also tolerates an invalid/cyclic scene without hanging telemetry.
        for (auto id = ChipOf(world, chip.Id()); id != entt::null && depth < 256; id = ChipOf(world, id)) ++depth;
        t.depth = std::max(t.depth, depth);
    });
    world.Each<const PieceState>([&](pixie::Entity, const PieceState& state) { if (state.dirty) ++t.dirty; });
    world.Each<const WireState>([&](pixie::Entity, const WireState& state) {
        if (!state.pending.empty()) ++t.moving;
        t.pending += state.pending.size();
    });
    t.settled = t.dirty == 0 && t.pending == 0 && ChipsSettled(world);
    const std::array<double,9> values={static_cast<double>(t.pieces),static_cast<double>(t.wires),static_cast<double>(t.chips),
        static_cast<double>(t.dirty),static_cast<double>(t.moving),static_cast<double>(t.pending),
        static_cast<double>(t.depth),static_cast<double>(t.lastBatchSteps),t.simulatedSeconds};
    for(std::size_t i=0;i<values.size();++i) world.GetTelemetry().SetGauge(t.gauges[i],values[i]);
}

void RefreshTelemetry(pixie::World& world) {
    if (!world.GetTelemetry().Enabled()) return;
    auto& t=TelemetryOf(world);
    const auto now=std::chrono::steady_clock::now();
    if(t.refresh==std::chrono::steady_clock::time_point{} || now-t.refresh>=std::chrono::milliseconds(500)) {
        SampleTelemetry(world);t.refresh=now;
    }
}

pxRect TelemetryRect(pxVec2 viewport) { return {std::max(100.0, viewport.x - 286.0), 218.0, 274.0, 222.0}; }

void DrawTelemetry(pixie::World& world, pixie::ScreenCanvas& screen) {
    auto& t = TelemetryOf(world);
    if (!t.visible) return;
    const auto now = std::chrono::steady_clock::now();
    if (t.frameWindow == std::chrono::steady_clock::time_point{}) t.frameWindow = now;
    ++t.frames;
    const double frameSeconds = std::chrono::duration<double>(now - t.frameWindow).count();
    if (frameSeconds >= 0.5) { t.fps = static_cast<double>(t.frames) / frameSeconds; t.frames = 0; t.frameWindow = now; }
    RefreshTelemetry(world);
    const auto bounds = TelemetryRect(screen.Size());
    const double x = bounds.x, y = bounds.y;
    screen.Rect({x, y}, {274.0, 222.0}, {16, 20, 32, 235});
    const pixie::TextStyle text{"assets/inter-regular.ttf", 12.0, {210, 220, 235}};
    const std::string lines[] = {
        std::format("Circuit [F4] | metrics {}",world.GetTelemetry().Enabled()?"on":"off"),
        std::format("{:.1f} FPS | {}", t.fps, t.settled ? "settled" : "propagating"),
        std::format("Pieces {} | wires {}", t.pieces, t.wires),
        std::format("Chips {} | depth {}", t.chips, t.depth),
        std::format("Dirty {} | moving wires {}", t.dirty, t.moving),
        std::format("Pending wire events {}", t.pending),
        std::format("Steps {} | last batch {}", t.steps, t.lastBatchSteps),
        std::format("Circuit time {:.2f} s", t.simulatedSeconds),
        std::format("Sim CPU {:.3f} ms | peak {:.3f}", t.simulation.meanMs, t.simulation.peakMs),
        std::format("Update {:.3f} | overlay {:.3f} ms", t.update.meanMs, t.overlay.meanMs),
        std::format("Observer {:.3f} ms (2 Hz)", t.observer.meanMs)
    };
    for (std::size_t i = 0; i < std::size(lines); ++i) screen.Text(lines[i], {x + 10.0, y + 8.0 + static_cast<double>(i) * 19.0}, text);
}
