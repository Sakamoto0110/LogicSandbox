#include "Check.hpp"
#include "Rig.hpp"
#include "Telemetry.hpp"

TEST(TelemetrySamplesStateWithoutChangingPropagationOrPendingSignals) {
    Rig observed(false, false, true), hidden(false, false, true);
    const auto a = CreatePiece(observed.world, PieceKind::In, {-200, 0});
    const auto b = CreatePiece(hidden.world, PieceKind::In, {-200, 0});
    const auto x = CreatePiece(observed.world, PieceKind::Lamp, {200, 0});
    const auto y = CreatePiece(hidden.world, PieceKind::Lamp, {200, 0});
    const auto w = CreateWire(observed.world, a, x, 0, {}), v = CreateWire(hidden.world, b, y, 0, {});
    hidden.Press(pixie::Key::F4);
    hidden.world.GetTelemetry().SetEnabled(false);
    CHECK(!TelemetryOf(hidden.world).visible);
    for (int step = 0; step < 96; ++step) {
        if (step % 11 == 0) {
            a.Get<Piece>().on = !a.Get<Piece>().on; b.Get<Piece>().on = a.Get<Piece>().on;
            MarkPieceDirty(a); MarkPieceDirty(b);
        }
        observed.Run(1); hidden.Run(1);
        SampleTelemetry(observed.world);
        const auto& first = w.Get<WireState>(); const auto& second = v.Get<WireState>();
        CHECK(first.sent == second.sent && first.arrived == second.arrived && first.front == second.front);
        CHECK(first.pending.size() == second.pending.size());
        for (std::size_t i = 0; i < first.pending.size() && i < second.pending.size(); ++i)
            CHECK(first.pending[i].value == second.pending[i].value && first.pending[i].at == second.pending[i].at);
        CHECK(OutputOf(x) == OutputOf(y));
    }
    const auto& t = TelemetryOf(observed.world);
    CHECK(t.pieces == 2 && t.wires == 1 && t.chips == 0);
    CHECK(t.steps == 96 && t.simulation.samples == 96);
    CHECK(TelemetryOf(hidden.world).steps == 96 && TelemetryOf(hidden.world).simulation.samples == 0);
}

TEST(TelemetryOverlayConsumesNewPressesAndF4ReleasesItsSurface) {
    Rig rig(false, false, true);
    rig.Press(static_cast<pixie::Key>('1'));
    const auto bounds = TelemetryRect({1280, 720});
    const pxPoint at(bounds.x + 40, bounds.y + 80);
    rig.Click(at);
    int count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++count; });
    CHECK(count == 0);
    rig.Press(pixie::Key::F4);
    rig.Click(at);
    count = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++count; });
    CHECK(count == 1);
}

TEST(TelemetryHiddenCircuitPanelKeepsEngineCollectionAndHeadlessCountersActive) {
    Rig rig(false,false,true);
    rig.Press(pixie::Key::F4);
    CHECK(!TelemetryOf(rig.world).visible && rig.world.GetTelemetry().Enabled());
    const auto before=TelemetryOf(rig.world).simulation.samples;
    rig.Run(3);
    CHECK(TelemetryOf(rig.world).simulation.samples==before+3);
    const auto input=CreatePiece(rig.world,PieceKind::In,{0,0});
    (void)input;
    TelemetryOf(rig.world).refresh={};
    rig.Run(1);
    bool found=false;
    for(const auto& metric:rig.world.GetTelemetry().Snapshot())
        if(metric.name=="circuit.pieces") {found=true;CHECK(metric.gauge==1);}
    CHECK(found);
    rig.Press(pixie::Key::F3);
    CHECK(!TelemetryOf(rig.world).visible); // F3 belongs to the native host, not circuit detail.
}

TEST(TelemetryOverlayDoesNotStealAnExistingDrag) {
    Rig rig(false, false, true);
    const auto piece = CreatePiece(rig.world, PieceKind::Power, {0, 0});
    const auto bounds = TelemetryRect({1280, 720});
    const pxPoint target(bounds.x + 90, bounds.y + 80);
    const auto expected = Sandbox::Snap(rig.camera.ScreenToWorld(target));
    rig.DragTo(rig.Screen({0, 0}), target);
    CHECK(piece.Get<pixie::Transform2D>().position == expected);
}
