#pragma once

#include "pixie/runtime/Entity.hpp"

#include <vector>

namespace pixie {
class World;
}

// How fast a change runs down a wire, in world units per second.
inline constexpr double kSignalSpeed = 240.0;

// What a step of the signals did that the game tells the player about.
struct SignalEvents {
    // Lamps that went from dark to lit, in this step.
    int lampsLit = 0;
};

// One step of the circuit, in two parts that never read what the other wrote in the same step, so
// the result does not depend on the order entities are visited in:
//
// 1. every piece marked in an earlier step evaluates its inputs (what has arrived at them); when
//    its output changes, the change starts down each of its wires;
// 2. every change on a wire runs `delta * kSignalSpeed` further; one that reaches the input marks
//    the piece there to evaluate in the next step.
//
// Clocks flip first, when their half period is up. Inside a chip, an input port reads the chip's
// input; an output port's change marks the chip, whose output follows it a step later, and a chip
// whose input changed marks its input ports. A wire's signal runs its length in world units, so the
// small wires inside a chip are quick.
//
// Pieces and wires without their state (made by a tool, or loaded) get it first, all marked.
SignalEvents StepSignals(pixie::World& world, double delta);

// The values arriving at `piece`'s inputs, in order; 0 where no wire is.
std::vector<bool> InputsOf(pixie::World& world, pixie::Entity piece);

// Whether `piece`'s output `index` is 1 (a lamp: whether it is lit).
bool OutputOf(pixie::Entity piece, std::size_t index = 0);
