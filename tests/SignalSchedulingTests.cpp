#include "Check.hpp"
#include "Rig.hpp"

TEST(SlowWirePresentationMovesBetweenStepsWithoutEarlyArrival) {
    Rig rig;
    const auto source = CreatePiece(rig.world, PieceKind::Power, {-256.0, 0.0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {0.0, 0.0});
    const auto wire = CreateWire(rig.world, source, lamp, 0, {});
    rig.Run(2);
    source.Get<Piece>().on = false;
    MarkPieceDirty(source);
    rig.Game().GetPanel().SetSignalSpeed(Panel::kMinSpeed);
    rig.Run(16);
    const auto before = wire.Get<WireState>();
    CHECK(!before.pending.empty() && before.arrived == 1);
    double previousFill = wire.Get<pixie::Path>().fill;
    for (int frame = 0; frame < 10; ++frame) {
        rig.Run(1);
        const auto& state = wire.Get<WireState>();
        CHECK(state.front == before.front && state.arrived == before.arrived);
        CHECK(state.pending.size() == before.pending.size());
        CHECK(state.pending.back().at == before.pending.back().at);
        const double fill = wire.Get<pixie::Path>().fill;
        CHECK(fill > previousFill && fill < 1.0);
        CHECK(rig.Lit(lamp));
        previousFill = fill;
    }
    rig.Game().GetPanel().TogglePause();
    rig.Run(20);
    CHECK(wire.Get<pixie::Path>().fill == previousFill);
    CHECK(wire.Get<WireState>().front == before.front);
    rig.Game().GetPanel().RequestStep();
    rig.Run(1);
    CHECK(wire.Get<WireState>().front > before.front);
    rig.Game().GetPanel().TogglePause();
    rig.Run(128);
    CHECK(wire.Get<WireState>().arrived == 0 && !rig.Lit(lamp));
}

namespace {

void SameSignals(Rig& a, Rig& b) {
    auto& left = a.world.Registry();
    auto& right = b.world.Registry();
    for (const auto [id, state] : left.view<const PieceState>().each()) {
        const auto* other = right.try_get<PieceState>(id);
        CHECK(other != nullptr);
        if (other == nullptr) {
            continue;
        }
        CHECK(state.outputs == other->outputs);
        CHECK(state.dirty == other->dirty);
        CHECK(state.level == other->level);
        CHECK(state.elapsed == other->elapsed);
        CHECK(state.held == other->held);
        CHECK(state.trace == other->trace);
        CHECK(state.presses == other->presses);
        CHECK(state.key == other->key && state.phase == other->phase);
    }
    for (const auto [id, state] : left.view<const WireState>().each()) {
        const auto* other = right.try_get<WireState>(id);
        CHECK(other != nullptr);
        if (other == nullptr) {
            continue;
        }
        CHECK(state.sent == other->sent && state.arrived == other->arrived);
        CHECK(state.front == other->front && state.shown == other->shown);
        CHECK(state.pending.size() == other->pending.size());
        for (std::size_t i = 0; i < state.pending.size() && i < other->pending.size(); ++i) {
            CHECK(state.pending[i].value == other->pending[i].value);
            CHECK(state.pending[i].at == other->pending[i].at);
        }
        const auto& path = left.get<pixie::Path>(id);
        const auto& otherPath = right.get<pixie::Path>(id);
        CHECK(path.fill == otherPath.fill && path.color == otherPath.color && path.fillColor == otherPath.fillColor);
    }
}

struct Circuit {
    Rig rig;
    pixie::Entity source;
    pixie::Entity button;
    pixie::Entity pad;
    pixie::Entity lamp;

    Circuit() {
        source = CreatePiece(rig.world, PieceKind::Power, {-300.0, 0.0});
        button = CreatePiece(rig.world, PieceKind::Button, {-300.0, 300.0});
        pad = CreatePiece(rig.world, PieceKind::Pinpad, {-300.0, 450.0});
        const auto clock = CreatePiece(rig.world, PieceKind::Clock, {-300.0, 150.0});
        clock.Get<Piece>().period = 0.03125;
        const auto gate = CreatePiece(rig.world, PieceKind::Xor, {0.0, 0.0});
        lamp = CreatePiece(rig.world, PieceKind::Lamp, {200.0, 0.0});
        const auto probe = CreatePiece(rig.world, PieceKind::Probe, {200.0, 200.0});
        const auto q = CreatePiece(rig.world, PieceKind::Nor, {0.0, 400.0});
        const auto nq = CreatePiece(rig.world, PieceKind::Nor, {200.0, 400.0});
        StepSignals(rig.world, Rig::kStep);
        CreateWire(rig.world, source, gate, 0, {});
        CreateWire(rig.world, clock, gate, 1, {});
        CreateWire(rig.world, gate, lamp, 0, {});
        CreateWire(rig.world, button, probe, 0, {});
        CreateWire(rig.world, pad, probe, 1, {}, kPinpadK);
        CreateWire(rig.world, q, nq, 0, {});
        CreateWire(rig.world, nq, q, 0, {});
        CreateWire(rig.world, button, q, 1, {});
        CreateWire(rig.world, source, nq, 1, {});
    }
};

} // namespace

TEST(SignalBatchesKeepClocksPressesFeedbackAndEveryProbeSample) {
    Circuit single;
    Circuit batch;
    for (int frame = 0; frame < 80; ++frame) {
        for (Circuit* circuit : {&single, &batch}) {
            if (frame % 3 == 0) {
                circuit->source.Get<Piece>().on = !circuit->source.Get<Piece>().on;
                // Direct flag writes remain valid at the boundary, without the queue helper.
                circuit->source.Get<PieceState>().dirty = true;
                PressPinpad(circuit->pad, frame % 12);
            }
            if (frame % 7 == 0) {
                HoldButton(circuit->button, true);
            } else if (frame % 7 == 1) {
                HoldButton(circuit->button, false);
            }
        }
        int lamps = 0;
        for (int i = 0; i < 16; ++i) {
            lamps += StepSignals(single.rig.world, Rig::kStep).lampsLit;
        }
        CHECK(StepSignals(batch.rig.world, Rig::kStep, 16).lampsLit == lamps);
        SameSignals(single.rig, batch.rig);
    }
}

TEST(StandaloneSignalStepsReadDirectDirtyWritesEveryTime) {
    Rig rig;
    const auto power = CreatePiece(rig.world, PieceKind::Power, {0.0, 0.0});
    StepSignals(rig.world, Rig::kStep);
    CHECK(OutputOf(power));
    for (const bool on : {false, true, false, true}) {
        power.Get<Piece>().on = on;
        power.Get<PieceState>().dirty = true;
        StepSignals(rig.world, Rig::kStep);
        CHECK(OutputOf(power) == on);
    }
    // There was no World::Step between those calls.
    CHECK(rig.world.Steps() == 0);
}

TEST(AnEmptySignalBatchLeavesNewPiecesUninitialized) {
    Rig rig;
    const auto power = CreatePiece(rig.world, PieceKind::Power, {0.0, 0.0});
    CHECK(power.Get<PieceState>().outputs.empty());
    CHECK(StepSignals(rig.world, Rig::kStep, 0).lampsLit == 0);
    CHECK(power.Get<PieceState>().outputs.empty());
    power.Remove<PieceState>();
    CHECK(StepSignals(rig.world, Rig::kStep, 0).lampsLit == 0);
    CHECK(!power.Has<PieceState>());
    StepSignals(rig.world, Rig::kStep, 1);
    CHECK(OutputOf(power));
}

TEST(SignalQueuesSurviveRemovalRecreationAndStorageReordering) {
    Circuit single;
    Circuit batch;
    for (Circuit* circuit : {&single, &batch}) {
        MarkPieceDirty(circuit->lamp);
        MarkPieceDirty(circuit->lamp);
        circuit->lamp.Remove<PieceState>();
        circuit->lamp.Add<PieceState>();
        auto discarded = CreatePiece(circuit->rig.world, PieceKind::Not, {600.0, 0.0});
        discarded.Add<PieceState>();
        MarkPieceDirty(discarded);
        discarded.Destroy();
        CreatePiece(circuit->rig.world, PieceKind::Clock, {600.0, 0.0});
        // Reorder the leading storage, rather than relying on entity numbers for visitation order.
        circuit->rig.world.Registry().sort<Piece>([](const Piece& a, const Piece& b) { return a.kind < b.kind; });
    }
    for (int frame = 0; frame < 8; ++frame) {
        for (int i = 0; i < 16; ++i) {
            StepSignals(single.rig.world, Rig::kStep);
        }
        StepSignals(batch.rig.world, Rig::kStep, 16);
        SameSignals(single.rig, batch.rig);
    }
}

TEST(ABatchPreservesAPulseShorterThanItsWireAndTheNextStepResponse) {
    Rig rig;
    const auto power = CreatePiece(rig.world, PieceKind::Power, {0.0, 0.0});
    const auto lamp = CreatePiece(rig.world, PieceKind::Lamp, {200.0, 0.0});
    power.Get<Piece>().on = false;
    StepSignals(rig.world, Rig::kStep);
    const auto wire = CreateWire(rig.world, power, lamp, 0, {});
    StepSignals(rig.world, Rig::kStep, 8);
    power.Get<Piece>().on = true;
    MarkPieceDirty(power);
    StepSignals(rig.world, Rig::kStep, 1);
    power.Get<Piece>().on = false;
    MarkPieceDirty(power);
    StepSignals(rig.world, Rig::kStep, 4);
    CHECK(!OutputOf(lamp) && wire.Get<WireState>().pending.size() == 2);
    StepSignals(rig.world, Rig::kStep, 1);
    CHECK(wire.Get<WireState>().arrived == 1 && !OutputOf(lamp));
    StepSignals(rig.world, Rig::kStep, 1);
    CHECK(wire.Get<WireState>().arrived == 0 && OutputOf(lamp));
    StepSignals(rig.world, Rig::kStep, 1);
    CHECK(!OutputOf(lamp));
}
