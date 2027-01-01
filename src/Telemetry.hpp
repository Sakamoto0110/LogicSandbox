#pragma once

#include <chrono>
#include <cstdint>
#include <array>
#include "pixie/core/Telemetry.hpp"
#include <pixie/pxRect.hpp>
#include <pixie/math/pxVec.hpp>

namespace pixie { class World; class ScreenCanvas; }

struct CircuitTelemetry {
    explicit CircuitTelemetry(pixie::Telemetry& metrics);
    bool visible = false;
    pixie::MetricHandle simulationMetric, updateMetric, overlayMetric, observerMetric, stepMetric;
    std::array<pixie::MetricHandle,9> gauges;
    const pixie::TimingStats &simulation, &update, &overlay, &observer;
    std::uint64_t steps = 0;
    int lastBatchSteps = 0;
    double simulatedSeconds = 0.0;
    std::size_t pieces = 0, wires = 0, chips = 0, dirty = 0, moving = 0, pending = 0;
    std::size_t depth = 0;
    bool settled = false;
    double fps = 0.0;
    std::uint64_t frames = 0;
    std::chrono::steady_clock::time_point refresh{}, frameWindow{};
};

CircuitTelemetry& TelemetryOf(pixie::World& world);
// Read-only sampling of logical state. Callers choose their sampling cadence.
void SampleTelemetry(pixie::World& world);
// Population sampling is independent of panel visibility and also runs in headless updates.
void RefreshTelemetry(pixie::World& world);
void DrawTelemetry(pixie::World& world, pixie::ScreenCanvas& screen);
pxRect TelemetryRect(pxVec2 viewport);
