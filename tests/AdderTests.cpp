#include "Adder.hpp"
#include "Check.hpp"

#include "pixie/runtime/Sprite.hpp"

#include <algorithm>
#include <filesystem>

namespace {

std::filesystem::path Folder() {
    return TemplatesFolder("LogicSandbox");
}

// The templates, built afresh in the tests' own folder.
bool Fresh() {
    std::error_code error;
    std::filesystem::remove_all(Folder(), error);
    return adder::BuildAll(Folder());
}

// A chip of `name` with an In port wired to each input and an Out port on each output.
struct Bench {
    pixie::Entity chip;
    std::vector<pixie::Entity> ins;
    std::vector<pixie::Entity> outs;
};

Bench MakeBench(Rig& rig, std::string_view name) {
    Bench bench;
    bench.chip = adder::Place(rig, name, Folder(), pxPoint(0.0, 0.0));
    const PieceGeometry geometry = *GeometryOf(bench.chip);
    for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
        const pxPoint pin = geometry.inputs[i].end;
        bench.ins.push_back(adder::Port(rig, PieceKind::In, pxPoint(pin.x - 128.0, pin.y), ""));
        adder::Wire(rig, bench.ins.back(), 0, bench.chip, static_cast<int>(i));
    }
    for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
        const pxPoint pin = geometry.outputs[i].end;
        bench.outs.push_back(adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 128.0, pin.y), ""));
        adder::Wire(rig, bench.chip, static_cast<int>(i), bench.outs.back(), 0);
    }
    return bench;
}

// Sets the bench's inputs to the bits of `value`, input 0 lowest, and reads its outputs once settled.
int Apply(Rig& rig, Bench& bench, int value) {
    for (std::size_t i = 0; i < bench.ins.size(); ++i) {
        bench.ins[i].Get<Piece>().on = ((value >> i) & 1) != 0;
        if (auto* state = bench.ins[i].TryGet<PieceState>()) {
            state->dirty = true;
        }
    }
    return adder::Settle(rig, [&] {
        int out = 0;
        for (std::size_t i = 0; i < bench.outs.size(); ++i) {
            out |= OutputOf(bench.outs[i]) ? 1 << i : 0;
        }
        return out;
    });
}

} // namespace

// The half adder's chip: two inputs (A, B), two outputs (S, C), and its truth table.
TEST(TheHalfAdderChipAdds) {
    CHECK(Fresh());
    Rig rig;
    Bench bench = MakeBench(rig, adder::kHalf);
    CHECK(bench.ins.size() == 2 && bench.outs.size() == 2);
    const ChipPorts ports = PortsOf(rig.world, bench.chip);
    CHECK(ports.inputs[0].Get<Piece>().label == "A" && ports.inputs[1].Get<Piece>().label == "B");
    CHECK(ports.outputs[0].Get<Piece>().label == "S" && ports.outputs[1].Get<Piece>().label == "C");
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            const int out = Apply(rig, bench, a | b << 1);
            CHECK(out == ((a ^ b) | (a & b) << 1));
        }
    }
}

// The full adder's chip, made of two half-adder chips and an OR: its eight cases.
TEST(TheFullAdderChipAdds) {
    CHECK(Fresh());
    Rig rig;
    Bench bench = MakeBench(rig, adder::kFull);
    CHECK(bench.ins.size() == 3 && bench.outs.size() == 2);
    // Two half-adder chips inside, each with its own content.
    int chips = 0;
    for (const pixie::Entity e : ContentsOf(rig.world, bench.chip)) {
        chips += e.Get<Inside>().chip == bench.chip.Id() && e.Has<Chip>() ? 1 : 0;
    }
    CHECK(chips == 2);
    for (int value = 0; value < 8; ++value) {
        const int total = (value & 1) + (value >> 1 & 1) + (value >> 2 & 1);
        CHECK(Apply(rig, bench, value) == total);
    }
}

// The 8-bit adder: eight full-adder chips in a ripple, between 17 switches and 9 lights.
TEST(TheEightBitAdderAdds) {
    CHECK(Fresh());
    Rig rig;
    adder::Demo demo = adder::BuildDemo8(rig, Folder());
    CHECK(demo.chip && demo.a.size() == 8 && demo.b.size() == 8 && demo.sum.size() == 8 && demo.cout && demo.cin);
    CHECK(demo.chip.Get<Piece>().inputs == 17 && demo.chip.Get<Piece>().outputs == 9);
    CHECK(adder::Settle(rig, [&] { return adder::Read(demo); }) == 155);
    const struct {
        int a, b;
        bool cin;
    } cases[] = {{0, 0, false}, {1, 1, false}, {200, 100, false}, {255, 255, true}, {255, 0, true}, {170, 85, false}};
    for (const auto& c : cases) {
        adder::Set(demo, c.a, c.b, c.cin);
        CHECK(adder::Settle(rig, [&] { return adder::Read(demo); }) == c.a + c.b + (c.cin ? 1 : 0));
    }
}

// Exploding a chip leaves its content loose at full size, its outside wires on its ports, and the
// circuit adding as before.
TEST(AnExplodedChipKeepsWorking) {
    CHECK(Fresh());
    Rig rig;
    Bench bench = MakeBench(rig, adder::kFull);
    CHECK(Apply(rig, bench, 0b011) == 0b10);
    rig.Game().SelectOnly(std::vector<pixie::Entity>{bench.chip});
    rig.Press(pixie::Key::X);
    CHECK(!bench.chip.IsAlive());
    CHECK(rig.Game().Message().starts_with("Exploded 1 chip"));
    // Its two half-adder chips and its OR are at the top now, with its ports.
    int chips = 0;
    int ports = 0;
    for (const pixie::Entity piece : rig.Game().Selection(rig.world)) {
        CHECK(!piece.Has<Inside>());
        chips += piece.Get<Piece>().kind == PieceKind::Chip ? 1 : 0;
        ports += IsInputPort(piece.Get<Piece>().kind) || IsOutputPort(piece.Get<Piece>().kind) ? 1 : 0;
    }
    CHECK(chips == 2 && ports == 5);
    CHECK(Apply(rig, bench, 0b111) == 0b11);
    CHECK(Apply(rig, bench, 0b001) == 0b01);
}

// A circuit with chips saves and loads whole, and a copied chip pastes with its content.
TEST(ChipsSaveLoadAndCopyWhole) {
    CHECK(Fresh());
    std::error_code error;
    const std::filesystem::path saves = SavesFolder("LogicSandbox");
    std::filesystem::remove_all(saves, error);
    Rig rig;
    Bench bench = MakeBench(rig, adder::kFull);
    int entities = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++entities; });
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "bench", saves).ok);
    RemovePiece(rig.world, bench.chip);
    // Loaded from the Load menu: the whole circuit, in place of what is on screen.
    rig.PressWithControl(pixie::Key::O);
    const std::vector<SaveInfo> listed = rig.Game().Saves();
    for (std::size_t i = 0; i < listed.size(); ++i) {
        if (listed[i].name == "bench" && !listed[i].bundle) {
            const pxRect r = Sandbox::MenuRowRect(static_cast<int>(i));
            rig.Click(pxPoint(r.x + 8.0, r.y + 8.0));
        }
    }
    CHECK(rig.Game().Message() == "Loaded \"bench\".");
    int loaded = 0;
    pixie::Entity chip;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        ++loaded;
        if (p.kind == PieceKind::Chip && !e.Has<Inside>() && e.Get<Chip>().name == adder::kFull) {
            chip = e;
        }
    });
    CHECK(loaded == entities && chip);
    // The loaded entities are new ones: the bench's ports, found again top to bottom.
    bench = Bench{chip, {}, {}};
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (!e.Has<Inside>() && p.kind == PieceKind::In) {
            bench.ins.push_back(e);
        } else if (!e.Has<Inside>() && p.kind == PieceKind::Out) {
            bench.outs.push_back(e);
        }
    });
    const auto byHeight = [](pixie::Entity a, pixie::Entity b) {
        return a.Get<pixie::Transform2D>().position.y < b.Get<pixie::Transform2D>().position.y;
    };
    std::sort(bench.ins.begin(), bench.ins.end(), byHeight);
    std::sort(bench.outs.begin(), bench.outs.end(), byHeight);
    CHECK(bench.ins.size() == 3 && bench.outs.size() == 2);
    CHECK(Apply(rig, bench, 0b110) == 0b10);

    // Copy the chip; the paste is a second full adder with its own content.
    rig.Game().SelectOnly(std::vector<pixie::Entity>{chip});
    rig.PressWithControl(pixie::Key::C);
    rig.input.SetCursor(rig.Screen(pxPoint(0.0, 600.0)));
    rig.PressWithControl(pixie::Key::V);
    const std::vector<pixie::Entity> pasted = rig.Game().Selection(rig.world);
    CHECK(pasted.size() == 1 && pasted.front().Get<Piece>().kind == PieceKind::Chip && pasted.front().Id() != chip.Id());
    CHECK(ContentsOf(rig.world, pasted.front()).size() == ContentsOf(rig.world, chip).size());
}

// A closed chip hides its content from the engine's drawing; zoomed in until it is large on screen,
// it shows it.
TEST(ZoomingIntoAChipShowsItsGates) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, adder::kHalf, Folder(), pxPoint(0.0, 0.0));
    pixie::Entity gate;
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        if (e.Has<pixie::Sprite>()) {
            gate = e;
        }
    }
    CHECK(gate);
    rig.camera.SetZoom(1.0);
    PlaceContents(rig.world, &rig.camera);
    CHECK(!gate.Get<pixie::Sprite>().visible && !gate.Get<Inside>().shown);
    rig.camera.SetZoom(4.0);
    PlaceContents(rig.world, &rig.camera);
    CHECK(gate.Get<pixie::Sprite>().visible && gate.Get<Inside>().shown);
    // Inside the box, at its scale.
    const pxPoint at = gate.Get<pixie::Transform2D>().position;
    const pxVec2 half = BoxHalfSize(chip.Get<Piece>());
    CHECK(std::abs(at.x) < half.x && std::abs(at.y) < half.y);
    CHECK(std::abs(gate.Get<pixie::Transform2D>().scale.x) < kPieceSize / kSpritePixels);
}

// A clock flips every half period while it runs, and + / - change the period.
TEST(AClockTicks) {
    Rig rig;
    const pixie::Entity clock = CreatePiece(rig.world, PieceKind::Clock, pxPoint(0.0, 0.0));
    const pixie::Entity light = CreatePiece(rig.world, PieceKind::Out, pxPoint(160.0, 0.0));
    CreateWire(rig.world, clock, light, 0, {});
    clock.Get<Piece>().period = 0.25;
    int flips = 0;
    bool last = OutputOf(clock);
    for (int step = 0; step < 120; ++step) {
        rig.Run(1);
        flips += OutputOf(clock) != last ? 1 : 0;
        last = OutputOf(clock);
    }
    // Two seconds at a quarter of a second each way.
    CHECK(flips >= 7 && flips <= 9);
    rig.Game().SelectOnly(std::vector<pixie::Entity>{clock});
    rig.Press(pixie::Key::Minus);
    CHECK(std::abs(clock.Get<Piece>().period - 0.5) < 1e-9);
    // A click stops it.
    rig.Click(rig.Screen(pxPoint(0.0, 0.0)));
    CHECK(!clock.Get<Piece>().on);
    const bool held = OutputOf(clock);
    rig.Run(120);
    CHECK(OutputOf(clock) == held);
}

// L types a piece's label.
TEST(LLabelsAPiece) {
    Rig rig;
    const pixie::Entity port = CreatePiece(rig.world, PieceKind::In, pxPoint(0.0, 0.0));
    rig.Game().SelectOnly(std::vector<pixie::Entity>{port});
    rig.Press(pixie::Key::L);
    CHECK(rig.Game().IsNaming());
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
    rig.Press(pixie::Key::A);
    rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
    rig.Press(pixie::Key::Num0);
    rig.Press(pixie::Key::Enter);
    CHECK(port.Get<Piece>().label == "A0" && !rig.Game().IsNaming());
}

// Inside a chip, every wire's route starts at its output pin and ends at its input pin, in the
// chip's content space, at every depth.
TEST(RoutesInsideChipsMeetTheirPins) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, adder::kEight, Folder(), pxPoint(0.0, 0.0));
    int wires = 0;
    int off = 0;
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        const auto* wire = e.TryGet<::Wire>();
        if (wire == nullptr) {
            continue;
        }
        ++wires;
        const pixie::Entity from = rig.world.Wrap(wire->from);
        const pixie::Entity to = rig.world.Wrap(wire->to);
        const auto start = GeometryOf(from.Get<Piece>(), LocalTransform(from.Get<Inside>())).Output(static_cast<std::size_t>(wire->fromPin));
        const auto end = GeometryOf(to.Get<Piece>(), LocalTransform(to.Get<Inside>())).inputs[static_cast<std::size_t>(wire->toPin)];
        const std::vector<pxPoint>& points = e.Get<pixie::Path>().points;
        const bool meets = start && std::hypot(points.front().x - start->end.x, points.front().y - start->end.y) < 1e-6 &&
                           std::hypot(points.back().x - end.end.x, points.back().y - end.end.y) < 1e-6;
        if (!meets && off++ < 5) {
            std::printf("  off: %s pin %d -> %s pin %d, route (%.1f, %.1f) .. (%.1f, %.1f), pins (%.1f, %.1f) .. (%.1f, %.1f)\n",
                        std::string(DisplayName(from.Get<Piece>().kind)).c_str(), wire->fromPin,
                        std::string(DisplayName(to.Get<Piece>().kind)).c_str(), wire->toPin, points.front().x, points.front().y,
                        points.back().x, points.back().y, start ? start->end.x : 0.0, start ? start->end.y : 0.0, end.end.x, end.end.y);
        }
    }
    CHECK(wires > 100 && off == 0);
}

// A click on a small port's box switches it, though its pins' reach covers the box.
TEST(AClickOnASmallPortSwitchesIt) {
    Rig rig;
    const pixie::Entity port = CreatePiece(rig.world, PieceKind::In, pxPoint(0.0, 0.0));
    rig.camera.SetZoom(0.45);
    CHECK(!port.Get<Piece>().on);
    rig.Click(rig.Screen(pxPoint(0.0, 0.0)));
    CHECK(port.Get<Piece>().on);
    // Right on its output's end, a click still starts a wire.
    rig.Click(rig.OutputEnd(port));
    CHECK(rig.Game().IsWiring());
}
