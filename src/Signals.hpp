#pragma once

#include "pixie/runtime/Entity.hpp"

#include <vector>

namespace pixie {
class World;
}

// How long a change takes down any wire, short or long, inside a chip or not, in seconds of the
// circuit's own time: a circuit's timing is in how many wires and gates a signal passes, not in how
// it is drawn.
inline constexpr double kWireTime = 0.1;
// The panel's slider at its middle: the circuit's own time runs speed / kSignalSpeed times as fast as
// the frames' (see LogicSandboxProject), gates and wires alike.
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
// 2. every change on a wire runs `delta / kWireTime` of its length further; one that reaches the
//    input marks the piece there to evaluate in the next step.
//
// Clocks flip first, when their half period is up. Inside a chip, an input port reads the chip's
// input; an output port's change marks the chip, whose output follows it a step later, and a chip
// whose input changed marks its input ports.
//
// Pieces and wires without their state (made by a tool, or loaded) get it first. Pieces that have not
// evaluated yet settle first, at once, as if every wire were instant (see SettleNew in Signals.cpp):
// a circuit starts at rest.
SignalEvents StepSignals(pixie::World& world, double delta);

// Consecutive steps with no input or topology changes between them. Every step still runs in full,
// with the same delta. Direct writes to PieceState::dirty are read once at the start of the batch;
// later marks use the queue. Returns the sum of the steps' events. Zero steps leave the circuit alone.
SignalEvents StepSignals(pixie::World& world, double delta, int steps);

// Draw active wire fronts, including visible sealed-chip wave traces, at the fractional circuit
// time remaining after whole steps. Changes only Path presentation: arrivals, pending changes, and
// piece evaluation retain their discrete timing.
void PresentSignals(pixie::World& world, double remainder);

// Marks a piece to evaluate at the next step, and queues it when the signals already run. Does not
// add state to an uninitialized piece; StepSignals gives new pieces their state as before.
void MarkPieceDirty(pixie::Entity piece);

// Whether no sealed chip has an output change on its way. A chip at the top level is sealed: its
// content is not stepped wire by wire; when its inputs change it runs at once, wave by wave, a wave a
// wire, and each change of its outputs comes out when it would have, kWireTime a wave.
bool ChipsSettled(pixie::World& world);

// Tells the signals a wire was moved to another piece (its `from` or `to` changed), so they read
// inputs anew; making or removing a wire tells them by itself.
void MarkWiresChanged(pixie::World& world);

// The values arriving at `piece`'s inputs, in order; 0 where no wire is.
std::vector<bool> InputsOf(pixie::World& world, pixie::Entity piece);
// Whether something non-zero has arrived at each of `piece`'s input pins, by pin (a bus's pin is one).
std::vector<bool> ArrivedAtPins(pixie::World& world, pixie::Entity piece);

// Whether `piece`'s output `index` is 1 (a lamp: whether it is lit).
bool OutputOf(pixie::Entity piece, std::size_t index = 0);
