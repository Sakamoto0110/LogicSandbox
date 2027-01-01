#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace logic_circuit {

// An ID belongs to this Circuit instance and its current load. It is not a saved identity.
using EndpointId = std::uint64_t;

enum class EndpointKind : std::uint8_t {
    Switch,
    Button,
    Keypad,
    Pinpad,
    Indicator,
    SevenSegment,
    NumericDisplay,
    Probe
};

struct Endpoint {
    EndpointId id;
    EndpointKind kind;
    std::uint32_t signalCount;
    std::string label;
    std::string chip;
};

struct LoadResult {
    std::string error;
    explicit operator bool() const { return error.empty(); }
};

inline constexpr std::int32_t kPinpadConfirm = 10;
inline constexpr std::int32_t kPinpadClear = 11;

// Owns an isolated simulation. Drive a given instance from one thread at a time.
class Circuit {
public:
    Circuit();
    ~Circuit();
    Circuit(const Circuit&) = delete;
    Circuit& operator=(const Circuit&) = delete;

    // A successful load resets signal state and invalidates endpoint IDs and views.
    // A failed load leaves the current circuit and its IDs intact.
    LoadResult LoadBundle(std::string_view json);
    LoadResult LoadScene(std::string_view json);
    std::span<const Endpoint> Endpoints() const;

    // The first tick settles the initial circuit. Apply inputs between calls to Step.
    // A zero-tick step is a no-op. Negative ticks and nonpositive or nonfinite intervals are rejected.
    bool Step(std::int32_t ticks = 1, double secondsPerTick = 1.0 / 60.0);

    bool SetSwitch(EndpointId id, bool on);
    bool SetButtonHeld(EndpointId id, bool held);
    bool SetKeypadKey(EndpointId id, std::int32_t key); // -1 releases the selected key.
    bool PressPinpadKey(EndpointId id, std::int32_t key); // Digits, confirm, or clear. May fill the queue.

    // Writes signalCount values of 0 or 1 for an indicator, display, or probe.
    // Displays use authored pin order. Invalid endpoints or undersized buffers leave the buffer intact.
    bool ReadSignals(EndpointId id, std::span<std::uint8_t> values) const;

private:
    struct Impl;
    void Publish(std::unique_ptr<Impl> candidate);
    std::unique_ptr<Impl> impl_;
};

} // namespace logic_circuit
