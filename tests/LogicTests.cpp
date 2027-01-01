#include "Check.hpp"
#include "GateShapes.hpp"
#include "Rig.hpp"

#include <cmath>
#include <numbers>
#include <vector>

namespace {

// The truth of a gate, written the plain way, for every number of inputs.
bool Expected(PieceKind kind, const std::vector<bool>& in) {
    int ones = 0;
    for (const bool v : in) {
        ones += v ? 1 : 0;
    }
    const int n = static_cast<int>(in.size());
    switch (kind) {
    case PieceKind::And: return ones == n;
    case PieceKind::Or: return ones > 0;
    case PieceKind::Not: return !in[0];
    case PieceKind::Xor: return ones % 2 == 1;
    case PieceKind::Nand: return ones < n;
    case PieceKind::Nor: return ones == 0;
    case PieceKind::Xnor: return ones % 2 == 0;
    case PieceKind::Buf: return in[0];
    default: return false;
    }
}

bool Near(pxPoint a, pxPoint b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
}

} // namespace

TEST(EveryGateFollowsItsTruthTable) {
    for (int k = 0; k < 8; ++k) {
        const auto kind = static_cast<PieceKind>(k);
        for (int requested = 1; requested <= 4; ++requested) {
            Piece piece;
            piece.kind = kind;
            piece.inputs = InputCount(kind, requested);
            const int n = piece.inputs;
            for (int bits = 0; bits < (1 << n); ++bits) {
                std::vector<bool> in;
                for (int i = 0; i < n; ++i) {
                    in.push_back(((bits >> i) & 1) != 0);
                }
                CHECK(Evaluate(piece, in) == Expected(kind, in));
            }
        }
    }
    // Inputs with nothing wired read 0.
    Piece nand;
    nand.kind = PieceKind::Nand;
    nand.inputs = 3;
    CHECK(Evaluate(nand, std::vector<bool>{true}));
}

TEST(SourcesLampsAndRelaysPassTheirValue) {
    Piece power;
    power.kind = PieceKind::Power;
    CHECK(Evaluate(power, {}) && InputCount(PieceKind::Power, 3) == 0);
    power.on = false;
    CHECK(!Evaluate(power, {}));
    for (const PieceKind kind : {PieceKind::Lamp, PieceKind::Relay}) {
        Piece piece;
        piece.kind = kind;
        CHECK(InputCount(kind, 4) == 1);
        CHECK(Evaluate(piece, std::vector<bool>{true}) && !Evaluate(piece, std::vector<bool>{false}));
    }
    CHECK(InputCount(PieceKind::Not, 4) == 1 && InputCount(PieceKind::And, 9) == 4 && InputCount(PieceKind::Or, 0) == 1);
}

TEST(GatesJsonIsBuiltIn) {
    const GateShape* and2 = FindGateShape("and");
    CHECK(and2 != nullptr);
    if (and2 != nullptr) {
        for (int n = 1; n <= 4; ++n) {
            CHECK(and2->Inputs(GateShape::kLeft, n).size() == static_cast<std::size_t>(n));
        }
        CHECK(and2->outputSide == GateShape::kRight && and2->output.has_value());
    }
    const GateShape* lamp = FindGateShape("lamp-off");
    CHECK(lamp != nullptr && !lamp->output && lamp->Inputs(GateShape::kBottom, 1).size() == 1);
    CHECK(FindGateShape("power-on") != nullptr && FindGateShape("nothing") == nullptr);
}

TEST(PinsTurnAndMirrorWithThePiece) {
    Piece gate;
    gate.kind = PieceKind::And;
    gate.inputs = 2;
    const double scale = kPieceSize / kSpritePixels;
    const pixie::Transform2D plain{pxPoint(100.0, 50.0), 0.0, pxVec2(scale, scale)};
    const PieceGeometry g = GeometryOf(gate, plain);
    CHECK(g.inputs.size() == 2 && g.Output().has_value());
    // The output on the right, pointing right; the inputs on the left, pointing left, top one first.
    CHECK(g.Output()->end.x > 100.0 + kPieceSize * 0.3 && std::abs(g.Output()->out.x - 1.0) < 1e-9);
    CHECK(g.inputs[0].end.x < 100.0 - kPieceSize * 0.3 && g.inputs[0].out.x < -0.99 && g.inputs[0].end.y < g.inputs[1].end.y);
    // The stub reaches kStub out of the body.
    CHECK(std::abs(std::hypot(g.Output()->end.x - g.Output()->base.x, g.Output()->end.y - g.Output()->base.y) - kStub) < 1e-9);

    // Turned a quarter, the output points down (+Y); mirrored, it is on the left.
    const pixie::Transform2D turned{pxPoint(100.0, 50.0), std::numbers::pi / 2.0, pxVec2(scale, scale)};
    const PieceGeometry t = GeometryOf(gate, turned);
    CHECK(t.Output()->end.y > 50.0 + kPieceSize * 0.3 && t.Output()->out.y > 0.99);
    const pixie::Transform2D mirrored{pxPoint(100.0, 50.0), 0.0, pxVec2(-scale, scale)};
    const PieceGeometry m = GeometryOf(gate, mirrored);
    CHECK(m.Output()->end.x < 100.0 - kPieceSize * 0.3 && m.Output()->out.x < -0.99 && m.inputs[0].out.x > 0.99);

    // A relay's pins sit across its circle, and turn too.
    Piece relay;
    relay.kind = PieceKind::Relay;
    const PieceGeometry r = GeometryOf(relay, pixie::Transform2D{pxPoint(0.0, 0.0), std::numbers::pi / 2.0, pxVec2(1.0, 1.0)});
    CHECK(r.inputs.size() == 1 && Near(r.Output()->end, pxPoint(0.0, kRelayRadius + kStub)));
}

TEST(TheBodyIsWhereTheGateIsDrawn) {
    Piece gate;
    gate.kind = PieceKind::Or;
    const double scale = kPieceSize / kSpritePixels;
    const pixie::Transform2D at{pxPoint(0.0, 0.0), 0.0, pxVec2(scale, scale)};
    CHECK(BodyContains(gate, at, pxPoint(0.0, 0.0)));
    CHECK(!BodyContains(gate, at, pxPoint(0.0, -30.0)));  // above the body, inside the sprite
    CHECK(!BodyContains(gate, at, pxPoint(200.0, 0.0)));
}

// A change takes its time down a wire, and the piece at its end answers one step after it arrives.
TEST(ASignalTakesItsTimeAndAGateAnswersAStepAfter) {
    Rig rig;
    const pixie::Entity power = CreatePiece(rig.world, PieceKind::Power, pxPoint(-200.0, 0.0));
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::Not, pxPoint(0.0, 0.0));
    const pixie::Entity lamp = CreatePiece(rig.world, PieceKind::Lamp, pxPoint(200.0, -80.0));
    power.Get<Piece>().on = false;
    // The pieces settle before they are wired, as they would in play.
    rig.Run(1);
    CreateWire(rig.world, power, gate, 0, {});
    const pixie::Entity out = CreateWire(rig.world, gate, lamp, 0, {});

    // Off into NOT: the NOT gave 1 as it settled, and the 1 runs to the lamp from the wire's making.
    // Every wire takes kWireTime, whatever its length.
    const int travel = static_cast<int>(std::ceil(kWireTime / Rig::kStep - 1e-9));
    // The change starts with the wire and moves from the first step, so it arrives in step `travel`.
    CHECK(travel >= 3);
    rig.Run(1);
    CHECK(OutputOf(gate) && !rig.Lit(lamp));
    rig.Run(travel - 2);
    CHECK(out.Get<WireState>().front < 1.0 && !rig.Lit(lamp));
    rig.Run(1);
    // Arrived in this step: the lamp evaluates in the next one.
    CHECK(out.Get<WireState>().arrived && !rig.Lit(lamp));
    rig.Run(1);
    CHECK(rig.Lit(lamp));
    CHECK(out.Get<pixie::Path>().fill == 1.0 && out.Get<pixie::Path>().color == kHigh);

    // Mid-way, the wire shows the front: the new value behind it, the old ahead.
    power.Get<Piece>().on = true;
    power.Get<PieceState>().dirty = true;
    rig.Run(1);
    const pixie::Entity in = WireInto(rig.world, gate, 0);
    CHECK(in.Get<WireState>().sent && !in.Get<WireState>().arrived && in.Get<pixie::Path>().fill > 0.0 &&
          in.Get<pixie::Path>().fill < 1.0);
    rig.Run(600);
    CHECK(!OutputOf(gate) && !rig.Lit(lamp));
}

// A NOT whose output feeds its input through a relay oscillates at a visible pace, not in an instant.
TEST(ALoopOscillates) {
    Rig rig;
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::Not, pxPoint(0.0, 0.0));
    const pixie::Entity relay = CreatePiece(rig.world, PieceKind::Relay, pxPoint(96.0, 96.0));
    // The pieces settle before they are wired, as they would in play: the loop then runs at the wires'
    // pace from its first change.
    rig.Run(1);
    CreateWire(rig.world, gate, relay, 0, {});
    CreateWire(rig.world, relay, gate, 0, {pxPoint(160.0, 160.0), pxPoint(-96.0, 160.0)});
    int changes = 0;
    bool last = OutputOf(gate);
    for (int i = 0; i < 1200; ++i) {
        rig.Run(1);
        changes += OutputOf(gate) != last ? 1 : 0;
        last = OutputOf(gate);
    }
    CHECK(changes >= 4 && changes < 600);
}
