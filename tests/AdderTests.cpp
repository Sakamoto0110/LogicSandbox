#include "Adder.hpp"
#include "Check.hpp"
#include "Library.hpp"

#include "pixie/runtime/Sprite.hpp"

#include <algorithm>
#include <filesystem>
#include <numbers>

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
            rig.ClickSave(i);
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

// A chip is sealed: its content stays hidden from the engine's drawing at any zoom, placed inside its
// box at its scale; and its content runs at once, a wave a gate, its output coming out when it would
// have: the half adder's sum after the wires outside it and its XOR's wave.
TEST(AChipIsSealed) {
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
    for (const double zoom : {1.0, 4.0, 64.0}) {
        rig.camera.SetZoom(zoom);
        PlaceContents(rig.world, &rig.camera);
        CHECK(!gate.Get<pixie::Sprite>().visible && !gate.Get<Inside>().shown);
    }
    const pxPoint at = gate.Get<pixie::Transform2D>().position;
    const pxVec2 half = BoxHalfSize(chip.Get<Piece>());
    CHECK(std::abs(at.x) < half.x && std::abs(at.y) < half.y);
    CHECK(std::abs(gate.Get<pixie::Transform2D>().scale.x) < kPieceSize / kSpritePixels);

    // A switch on A, wired in: the sum lights its wires' time and a wave for the chip's XOR later.
    const PieceGeometry geometry = *GeometryOf(chip);
    const pxPoint a = geometry.inputs[0].end;
    const pixie::Entity in = adder::Port(rig, PieceKind::In, pxPoint(a.x - 96.0, a.y), "A");
    adder::Wire(rig, in, 0, chip, 0);
    const pxPoint s = geometry.outputs[0].end;
    const pixie::Entity sum = adder::Port(rig, PieceKind::Out, pxPoint(s.x + 96.0, s.y), "S");
    adder::Wire(rig, chip, 0, sum, 0);
    adder::Settle(rig, [] { return 0; });
    CHECK(!OutputOf(sum));
    in.Get<Piece>().on = true;
    adder::Mark(in);
    int steps = 0;
    while (!OutputOf(sum) && steps < 1000) {
        rig.Run(1);
        ++steps;
    }
    CHECK(OutputOf(sum));
    std::fprintf(stderr, "half adder's sum through the sealed chip: %d steps\n", steps);
    CHECK(steps > 6 && steps < 60);
}

// A chip's gear reveals its content inside its box, at the box's scale, shown and in place, and a
// half adder in it has its own gear; the gear again hides it. Read-only: a click there selects only
// the chip itself.
TEST(AChipsGearRevealsItsContent) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, adder::kFull, Folder(), pxPoint(0.0, 0.0));
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.camera.SetZoom(2.0);
    PlaceContents(rig.world, &rig.camera);
    const std::optional<Gear> gear = Sandbox::GearOf(chip, rig.camera);
    CHECK(gear.has_value());
    if (!gear) {
        return;
    }
    // Too small on screen for a gear: none.
    rig.camera.SetZoom(0.05);
    CHECK(!Sandbox::GearOf(chip, rig.camera));
    rig.camera.SetZoom(2.0);
    CHECK(Sandbox::GearAt(rig.world, rig.camera, rig.Screen(gear->at)).Id() == chip.Id());

    rig.Click(rig.Screen(gear->at));
    CHECK(chip.Get<Chip>().revealed && !rig.Game().Viewing());
    PlaceContents(rig.world, &rig.camera);
    CHECK(ChipOpen(chip, rig.camera.Zoom()));
    const pixie::Transform2D content = ContentTransform(chip);
    std::vector<pixie::Entity> halves;
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        const Inside& inside = e.Get<Inside>();
        if (inside.chip != chip.Id()) {
            CHECK(!OnView(e));
            continue;
        }
        CHECK(OnView(e));
        if (e.Has<pixie::Transform2D>() && !e.Has<Wire>()) {
            const pxPoint at = Compose(content, ChipLocalTransform(e)).position;
            CHECK(std::hypot(e.Get<pixie::Transform2D>().position.x - at.x, e.Get<pixie::Transform2D>().position.y - at.y) < 1e-9);
        }
        if (e.Has<pixie::Sprite>()) {
            CHECK(e.Get<pixie::Sprite>().visible);
        }
        if (e.Has<Piece>() && e.Get<Piece>().kind == PieceKind::Chip) {
            halves.push_back(e);
        }
    }
    CHECK(halves.size() == 2);
    if (halves.empty()) {
        return;
    }
    // A half adder's own gear reveals its XOR and AND.
    rig.camera.SetZoom(8.0);
    rig.camera.SetCenter(halves.front().Get<pixie::Transform2D>().position);
    const std::optional<Gear> inner = Sandbox::GearOf(halves.front(), rig.camera);
    CHECK(inner.has_value());
    if (!inner) {
        return;
    }
    CHECK(Sandbox::GearAt(rig.world, rig.camera, rig.Screen(inner->at)).Id() == halves.front().Id());
    rig.Click(rig.Screen(inner->at));
    PlaceContents(rig.world, &rig.camera);
    int gates = 0;
    for (const pixie::Entity e : ContentsOf(rig.world, halves.front())) {
        if (e.Has<pixie::Sprite>()) {
            CHECK(e.Get<pixie::Sprite>().visible && OnView(e));
            ++gates;
        }
    }
    CHECK(gates == 2);
    // The full adder's gear again: everything in it hidden, the half adder still revealed for later.
    rig.camera.SetZoom(2.0);
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.Click(rig.Screen(gear->at));
    PlaceContents(rig.world, &rig.camera);
    CHECK(!chip.Get<Chip>().revealed && halves.front().Get<Chip>().revealed);
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        CHECK(!OnView(e));
        if (e.Has<pixie::Sprite>()) {
            CHECK(!e.Get<pixie::Sprite>().visible);
        }
    }
}

// Locked UI views reject edits; unlocking edits one instance. Explicit legacy template-editing APIs
// remain available for callers that intentionally request a global template transformation.
TEST(ChipLocksKeepUiEditsLocalWhileExplicitTemplateApisRemainAvailable) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity a = adder::Place(rig, adder::kFull, Folder(), pxPoint(0.0, 0.0));
    const pixie::Entity b = adder::Place(rig, adder::kFull, Folder(), pxPoint(0.0, 800.0));
    const auto halvesOf = [&](pixie::Entity chip) {
        std::vector<pixie::Entity> halves;
        for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
            if (e.Get<Inside>().chip == chip.Id() && e.Has<Piece>() && e.Get<Piece>().kind == PieceKind::Chip) {
                halves.push_back(e);
            }
        }
        return halves;
    };
    const std::vector<pixie::Entity> inA = halvesOf(a);
    const std::vector<pixie::Entity> inB = halvesOf(b);
    CHECK(inA.size() == 2 && inB.size() == 2);
    if (inA.size() != 2 || inB.size() != 2) {
        return;
    }
    const pixie::Entity half = inA.front();
    pixie::Entity twin;
    for (const pixie::Entity e : inB) {
        if (std::abs(e.Get<Inside>().position.x - half.Get<Inside>().position.x) < 1e-9 &&
            std::abs(e.Get<Inside>().position.y - half.Get<Inside>().position.y) < 1e-9) {
            twin = e;
        }
    }
    CHECK(twin);
    if (!twin) {
        return;
    }
    // Inside the first full adder; a click on a half adder selects it.
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.camera.SetZoom(2.0);
    PlaceContents(rig.world, &rig.camera);
    const pxPoint middle = rig.Screen(a.Get<pixie::Transform2D>().position);
    rig.Click(middle);
    rig.Click(middle);
    CHECK(ViewedChip(rig.world) == a.Id());
    PlaceContents(rig.world, &rig.camera);
    const pxPoint at = rig.Screen(half.Get<pixie::Transform2D>().position);
    rig.Click(pxPoint(at.x, at.y + 6.0));
    CHECK(rig.Game().Selection(rig.world).size() == 1 && rig.Game().Selection(rig.world).front().Id() == half.Id());
    // Locked contents do not change. Unlocking edits only this full-adder instance.
    const double scale = half.Get<Inside>().scale.x;
    rig.Press(pixie::Key::F);
    CHECK(half.Get<Inside>().scale.x == scale && twin.Get<Inside>().scale.x == scale);
    a.Get<Chip>().locked = false;
    a.Get<Chip>().placed = false;
    rig.Press(pixie::Key::F);
    CHECK(half.Get<Inside>().scale.x == -scale && twin.Get<Inside>().scale.x == scale);
    rig.Press(pixie::Key::F);
    CHECK(half.Get<Inside>().scale.x == scale && twin.Get<Inside>().scale.x == scale);

    // R, and the template turned too: on a copy of it in a folder of its own, placed again.
    const std::filesystem::path own = std::filesystem::temp_directory_path() / "logic-turn-test";
    std::error_code error;
    std::filesystem::remove_all(own, error);
    std::filesystem::create_directories(own, error);
    std::filesystem::copy_file(Folder() / "full adder.json", own / "full adder.json", error);
    const double rotation = half.Get<Inside>().rotation;
    CHECK(TurnInside(rig.world, half, true).size() == 2);
    CHECK(std::abs(std::remainder(half.Get<Inside>().rotation - rotation - std::numbers::pi / 2.0, 2.0 * std::numbers::pi)) < 1e-9);
    CHECK(std::abs(twin.Get<Inside>().rotation - half.Get<Inside>().rotation) < 1e-9);
    CHECK(TurnInTemplate(rig.world, half, true, own).ok);
    const std::vector<pixie::Entity> placed = PlaceTemplate(rig.world, rig.types, own / "full adder.json", pxPoint(0.0, 1600.0));
    CHECK(placed.size() == 1);
    // In the copy placed from it, the half adder in the same place among the others (its content's
    // middle moved with its bounds) is turned; a turn there reaches the others still.
    const auto byPlace = [](std::vector<pixie::Entity> halves) {
        std::sort(halves.begin(), halves.end(), [](pixie::Entity l, pixie::Entity r) { return l.Get<Inside>().position.y < r.Get<Inside>().position.y; });
        return halves;
    };
    const std::vector<pixie::Entity> again = placed.empty() ? std::vector<pixie::Entity>{} : byPlace(halvesOf(placed.front()));
    const std::vector<pixie::Entity> before = byPlace(inA);
    CHECK(again.size() == 2);
    for (std::size_t i = 0; i < again.size() && i < before.size(); ++i) {
        CHECK(std::abs(again[i].Get<Inside>().rotation - before[i].Get<Inside>().rotation) < 1e-9);
    }
    if (again.size() == 2) {
        const pixie::Entity mate = before[0].Id() == half.Id() ? again[0] : again[1];
        CHECK(TurnInside(rig.world, mate, false).size() == 3);
        CHECK(half.Get<Inside>().scale.x == -scale && twin.Get<Inside>().scale.x == -scale);
    }
    std::filesystem::remove_all(own, error);
}

// The one chip selected has a handle at its box's bottom right: dragging it resizes the box, its
// opposite corner staying, its content fitted again; with Shift the box keeps its shape. A saved
// circuit keeps the size. A device scales whole, its face with it.
TEST(DraggingAChipsHandleResizesIt) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, adder::kFull, Folder(), pxPoint(0.0, 0.0));
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.camera.SetZoom(1.0);
    PlaceContents(rig.world, &rig.camera);
    rig.Click(rig.Screen(chip.Get<pixie::Transform2D>().position));
    CHECK(rig.Game().Selection(rig.world).size() == 1);
    const auto corners = [&] {
        const PieceGeometry g = *GeometryOf(chip);
        double left = 1e9;
        double top = 1e9;
        for (const pxPoint p : g.body) {
            left = std::min(left, p.x);
            top = std::min(top, p.y);
        }
        return pxPoint(left, top);
    };
    const pxPoint before = corners();
    const pxVec2 half = BoxHalfSize(chip.Get<Piece>());
    const double scale = chip.Get<Chip>().contentScale;
    const std::optional<pxPoint> handle = Sandbox::ResizeHandle(chip, rig.camera);
    CHECK(handle.has_value());
    if (!handle) {
        return;
    }
    rig.DragTo(rig.Screen(*handle), rig.Screen(pxPoint(handle->x + 200.0, handle->y + 120.0)));
    const pxVec2 bigger = BoxHalfSize(chip.Get<Piece>());
    CHECK(std::abs(2.0 * bigger.x - (2.0 * half.x + 200.0)) < 8.0 && std::abs(2.0 * bigger.y - (2.0 * half.y + 120.0)) < 8.0);
    const pxPoint after = corners();
    CHECK(std::abs(after.x - before.x) < 1e-6 && std::abs(after.y - before.y) < 1e-6);
    CHECK(chip.Get<Chip>().contentScale >= scale);
    // With Shift, the shape kept.
    const std::optional<pxPoint> again = Sandbox::ResizeHandle(chip, rig.camera);
    if (again) {
        rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
        rig.DragTo(rig.Screen(*again), rig.Screen(pxPoint(again->x + 300.0, again->y + 10.0)));
        rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
        const pxVec2 kept = BoxHalfSize(chip.Get<Piece>());
        CHECK(std::abs(kept.x / kept.y - bigger.x / bigger.y) < 1e-6 && kept.x > bigger.x);
    }
    // Saved and loaded again, the size stays.
    const pxVec2 sized = BoxHalfSize(chip.Get<Piece>());
    const std::filesystem::path saves = std::filesystem::temp_directory_path() / "logic-resize-test";
    std::error_code error;
    std::filesystem::remove_all(saves, error);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "sized", saves).ok);
    std::optional<SaveInfo> save;
    for (const SaveInfo& each : ListSaves(saves)) {
        if (each.name == "sized" && (!save || save->bundle)) {
            save = each;
        }
    }
    CHECK(save.has_value());
    if (save) {
        Rig other;
        std::vector<pixie::Entity> added;
        CHECK(LoadFromLibrary(other.world, other.types, *save, pxPoint(0.0, 0.0), added).ok);
        bool found = false;
        other.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
            if (p.kind == PieceKind::Chip && !e.Has<Inside>()) {
                const pxVec2 loaded = BoxHalfSize(p);
                found = std::abs(loaded.x - sized.x) < 1e-6 && std::abs(loaded.y - sized.y) < 1e-6;
            }
        });
        CHECK(found);
    }
    std::filesystem::remove_all(saves, error);
}

// A double click on a chip takes the player inside it: its content at full size around 0, 0 and
// shown, the rest hidden, nothing to edit but a chip's turn; a double click on a chip in it goes in deeper; Esc goes
// back out a level, to the view it was entered from, and Leave to the circuit itself.
TEST(ADoubleClickGoesInsideAChip) {
    CHECK(Fresh());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, adder::kFull, Folder(), pxPoint(0.0, 0.0));
    const pixie::Entity lamp = adder::Port(rig, PieceKind::Out, pxPoint(-600.0, 0.0), "L");
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.camera.SetZoom(2.0);
    PlaceContents(rig.world, &rig.camera);
    // Its middle, clear of its gear.
    const pxPoint middle = rig.Screen(chip.Get<pixie::Transform2D>().position);
    rig.Click(middle);
    CHECK(!rig.Game().Viewing());
    rig.Click(middle);
    CHECK(rig.Game().Viewing() && ViewedChip(rig.world) == chip.Id());
    PlaceContents(rig.world, &rig.camera);
    std::vector<pixie::Entity> halves;
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        const Inside& inside = e.Get<Inside>();
        if (inside.chip != chip.Id()) {
            CHECK(!OnView(e));
            continue;
        }
        CHECK(OnView(e) && inside.shown);
        if (e.Has<pixie::Transform2D>() && !e.Has<Wire>()) {
            const pixie::Transform2D& t = e.Get<pixie::Transform2D>();
            CHECK(std::hypot(t.position.x - inside.position.x, t.position.y - inside.position.y) < 1e-9 && std::abs(t.scale.x - inside.scale.x) < 1e-9);
        }
        if (e.Has<Piece>() && e.Get<Piece>().kind == PieceKind::Chip) {
            halves.push_back(e);
        }
    }
    CHECK(halves.size() == 2);
    CHECK(!OnView(chip) && !OnView(lamp));
    const double zoomFull = rig.camera.Zoom();
    CHECK(std::abs(zoomFull - 2.0) > 1e-9);
    // The view frames the content, clear of the hotbar and the panel.
    const pxRect bounds = ContentBounds(rig.world, chip);
    const pxPoint topLeft = rig.Screen(pxPoint(bounds.x, bounds.y));
    const pxPoint bottomRight = rig.Screen(pxPoint(bounds.x + bounds.width, bounds.y + bounds.height));
    CHECK(topLeft.x > Sandbox::HotbarRect().x + Sandbox::HotbarRect().width && topLeft.y > 140.0);
    CHECK(bottomRight.x < 1280.0 && bottomRight.y < 720.0);
    // Read-only: a click selects nothing, Delete removes nothing.
    const std::size_t before = ContentsOf(rig.world, chip).size();
    if (halves.empty()) {
        return;
    }
    const pxPoint half = rig.Screen(halves.front().Get<pixie::Transform2D>().position);
    rig.Click(pxPoint(half.x, half.y + 6.0));
    // A click selects it (to turn it), nothing more; Delete removes nothing.
    CHECK(rig.Game().Selection(rig.world).size() == 1 && rig.Game().Selection(rig.world).front().Id() == halves.front().Id());
    CHECK(rig.Game().ViewPath().size() == 1);
    rig.Press(pixie::Key::Delete);
    CHECK(ContentsOf(rig.world, chip).size() == before);
    // Deeper: a double click on that half adder.
    rig.Click(pxPoint(half.x, half.y + 6.0));
    CHECK(rig.Game().ViewPath().size() == 2 && ViewedChip(rig.world) == halves.front().Id());

    // Esc: back to the full adder, as it was framed; the circuit's view after Leave(0).
    rig.Press(pixie::Key::Escape);
    CHECK(rig.Game().ViewPath().size() == 1 && ViewedChip(rig.world) == chip.Id());
    CHECK(std::abs(rig.camera.Zoom() - zoomFull) < 1e-9);
    rig.Game().Leave(rig.world, 0);
    rig.Frame();
    CHECK(!rig.Game().Viewing() && ViewedChip(rig.world) == entt::null);
    CHECK(std::abs(rig.camera.Zoom() - 2.0) < 1e-9 && std::abs(rig.camera.Center().x) < 1e-9);
    PlaceContents(rig.world, &rig.camera);
    CHECK(OnView(chip) && OnView(lamp));
    for (const pixie::Entity e : ContentsOf(rig.world, chip)) {
        CHECK(!OnView(e));
    }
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
        const auto start = GeometryOf(from)->Output(static_cast<std::size_t>(wire->fromPin));
        const auto end = GeometryOf(to)->inputs[static_cast<std::size_t>(wire->toPin)];
        const std::vector<pxPoint>& points = e.Get<pixie::Path>().points;
        const auto first = BoxPoint(e.Get<pixie::Transform2D>(), points.front());
        const auto last = BoxPoint(e.Get<pixie::Transform2D>(), points.back());
        const bool meets = start && std::hypot(first.x - start->end.x, first.y - start->end.y) < 1e-6 &&
                           std::hypot(last.x - end.end.x, last.y - end.end.y) < 1e-6;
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
