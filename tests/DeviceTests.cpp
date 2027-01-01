#include "Adder.hpp"
#include "Check.hpp"
#include "Rig.hpp"

#include "Library.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numbers>

namespace {

bool Near(pxPoint a, pxPoint b) {
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
}

// Clicks key `digit` of `keypad`.
void PressKey(Rig& rig, pixie::Entity keypad, int digit) {
    rig.Click(rig.Screen(BoxPoint(keypad.Get<pixie::Transform2D>(), KeypadKey(digit).center)));
}

std::vector<bool> Outputs(pixie::Entity piece) {
    std::vector<bool> outputs;
    for (std::size_t i = 0; i < 10; ++i) {
        outputs.push_back(OutputOf(piece, i));
    }
    return outputs;
}

} // namespace

// A keypad has ten keys and ten outputs, one-hot: a click on a key presses it, a click on the pressed
// key lets it go.
TEST(AKeypadIsOneHot) {
    Rig rig;
    // A legacy piece stays simulated and operable after leaving the placement palette.
    const pixie::Entity keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(0.0, 0.0));
    CHECK(keypad && keypad.Get<Piece>().value == -1);
    const PieceGeometry geometry = *GeometryOf(keypad);
    CHECK(geometry.inputs.empty() && geometry.outputs.size() == 10);
    rig.Run(2);
    CHECK(Outputs(keypad) == std::vector<bool>(10, false));

    PressKey(rig, keypad, 7);
    CHECK(keypad.Get<Piece>().value == 7);
    rig.Run(2);
    std::vector<bool> seven(10, false);
    seven[7] = true;
    CHECK(Outputs(keypad) == seven);

    PressKey(rig, keypad, 0);
    rig.Run(2);
    CHECK(keypad.Get<Piece>().value == 0 && OutputOf(keypad, 0) && !OutputOf(keypad, 7));
    PressKey(rig, keypad, 0);
    rig.Run(2);
    CHECK(keypad.Get<Piece>().value == -1 && Outputs(keypad) == std::vector<bool>(10, false));

    // Every key is found where it is drawn, and between keys there is none.
    for (int digit = 0; digit <= 9; ++digit) {
        CHECK(KeypadKeyAt(KeypadKey(digit).center) == digit);
    }
    CHECK(!KeypadKeyAt(pxPoint(KeypadKey(7).center.x + 12.0, KeypadKey(7).center.y)));
}

// A display has seven inputs, a to g, and no outputs; each segment shows what has arrived at its input.
TEST(ADisplayShowsItsInputs) {
    Rig rig;
    const pixie::Entity display = CreatePiece(rig.world, PieceKind::Display, pxPoint(0.0, 0.0));
    const PieceGeometry geometry = *GeometryOf(display);
    CHECK(geometry.inputs.size() == 7 && geometry.outputs.empty());
    const pixie::Entity a = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, -96.0));
    const pixie::Entity g = CreatePiece(rig.world, PieceKind::Power, pxPoint(-256.0, 96.0));
    CreateWire(rig.world, a, display, 0, {});
    CreateWire(rig.world, g, display, 6, {});
    rig.Run(120);
    CHECK(InputsOf(rig.world, display) == std::vector<bool>({true, false, false, false, false, false, true}));
    // The segments lie inside the display's body.
    for (int segment = 0; segment < 7; ++segment) {
        for (const pxPoint end : DisplaySegment(segment)) {
            CHECK(BodyContains(display.Get<Piece>(), display.Get<pixie::Transform2D>(), BoxPoint(display.Get<pixie::Transform2D>(), end)));
        }
    }
}

// A splitter carries two signals across each other: left to right and top to bottom, each its own.
TEST(ASplitterCrossesTwoChannels) {
    Rig rig;
    const pixie::Entity splitter = CreatePiece(rig.world, PieceKind::Splitter, pxPoint(0.0, 0.0));
    const PieceGeometry geometry = *GeometryOf(splitter);
    CHECK(geometry.inputs.size() == 2 && geometry.outputs.size() == 2);
    CHECK(geometry.inputs[0].end.x < 0.0 && geometry.outputs[0].end.x > 0.0);
    CHECK(geometry.inputs[1].end.y < 0.0 && geometry.outputs[1].end.y > 0.0);

    const pixie::Entity across = CreatePiece(rig.world, PieceKind::Power, pxPoint(-192.0, 0.0));
    const pixie::Entity down = CreatePiece(rig.world, PieceKind::Power, pxPoint(-192.0, -192.0));
    down.Get<Piece>().on = false;
    const pixie::Entity right = CreatePiece(rig.world, PieceKind::Lamp, pxPoint(192.0, -64.0));
    const pixie::Entity below = CreatePiece(rig.world, PieceKind::Lamp, pxPoint(-64.0, 192.0));
    CreateWire(rig.world, across, splitter, 0, {});
    CreateWire(rig.world, down, splitter, 1, {pxPoint(0.0, -96.0)});
    CreateWire(rig.world, splitter, right, 0, {}, 0);
    CreateWire(rig.world, splitter, below, 0, {}, 1);
    rig.Run(240);
    CHECK(rig.Lit(right) && !rig.Lit(below));
    down.Get<Piece>().on = true;
    down.Get<PieceState>().dirty = true;
    rig.Run(240);
    CHECK(rig.Lit(right) && rig.Lit(below));

    // Turned a quarter, its channels turn with it: the first now runs top to bottom.
    splitter.Get<pixie::Transform2D>().rotation = std::numbers::pi / 2.0;
    const PieceGeometry turned = *GeometryOf(splitter);
    CHECK(turned.inputs[0].end.y < 0.0 && std::abs(turned.inputs[0].end.x) < 1e-9);
    CHECK(BodyContains(splitter.Get<Piece>(), splitter.Get<pixie::Transform2D>(), pxPoint(5.0, 5.0)));
}

// A keypad's pressed key is saved with the circuit.
TEST(AKeypadsKeyIsSaved) {
    const std::filesystem::path saves = SavesFolder("LogicSandbox");
    std::error_code error;
    std::filesystem::remove_all(saves, error);
    Rig rig;
    const pixie::Entity keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(0.0, 0.0));
    CreatePiece(rig.world, PieceKind::Display, pxPoint(160.0, 0.0));
    keypad.Get<Piece>().value = 4;
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "devices", saves).ok);
    ClearCircuit(rig.world);
    std::vector<pixie::Entity> added;
    const std::vector<SaveInfo> listed = ListSaves(saves);
    CHECK(!listed.empty() && LoadFromLibrary(rig.world, rig.types, listed.front(), pxPoint(0.0, 0.0), added).ok);
    int keypads = 0;
    rig.world.Each<const Piece>([&](pixie::Entity, const Piece& p) {
        if (p.kind == PieceKind::Keypad) {
            ++keypads;
            CHECK(p.value == 4);
        }
    });
    CHECK(keypads == 1);
    std::filesystem::remove_all(saves, error);
}

// The 4- and 16-bit adders add, the 16-bit one as two 8-bit chips with the carry between them.
TEST(TheWiderAddersAdd) {
    const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
    std::error_code error;
    std::filesystem::remove_all(templates, error);
    CHECK(adder::BuildAll(templates) && adder::BuildFour(templates) && adder::BuildSixteen(templates));
    {
        Rig rig;
        adder::Demo demo = adder::BuildDemoOf(rig, templates, adder::kFour, 9, 6);
        CHECK(demo.a.size() == 4 && demo.sum.size() == 4);
        adder::Settle(rig, [] { return 0; });
        CHECK(adder::ReadWide(demo) == 15);
    }
    {
        Rig rig;
        adder::Demo demo = adder::BuildDemoOf(rig, templates, adder::kSixteen, 65535, 1);
        CHECK(demo.a.size() == 16 && demo.sum.size() == 16);
        adder::Settle(rig, [] { return 0; }, 100000);
        CHECK(adder::ReadWide(demo) == 65536);
    }
    // The longest carry of 32 bits: all ones, then B0 on; how many steps it ripples, at the default.
    CHECK(adder::BuildThirtyTwo(templates));
    {
        Rig rig;
        adder::Demo demo = adder::BuildDemoOf(rig, templates, adder::kThirtyTwo, 0xFFFFFFFFull, 0);
        adder::Settle(rig, [] { return 0; }, 100000);
        CHECK(adder::ReadWide(demo) == 0xFFFFFFFFull);
        demo.b[0].Get<Piece>().on = true;
        adder::Mark(demo.b[0]);
        int steps = 0;
        rig.Run(1);
        while (!adder::Quiet(rig) && steps < 100000) {
            rig.Run(1);
            ++steps;
        }
        std::fprintf(stderr, "steps for a carry through 32 bits: %d\n", steps);
        CHECK(adder::ReadWide(demo) == 0x100000000ull);
    }
    std::filesystem::remove_all(templates, error);
}

// A pack's bits travel on one bus wire, as one change, to every unpack it feeds: the same output feeds
// any number of buses. A bus goes only to an unpack of its width, and a wire never to a bus's pin.
TEST(ABusCarriesItsBitsToEveryUnpack) {
    Rig rig;
    const pixie::Entity pack = CreatePiece(rig.world, PieceKind::Pack, pxPoint(0.0, 0.0));
    const pixie::Entity first = CreatePiece(rig.world, PieceKind::Unpack, pxPoint(320.0, -160.0));
    const pixie::Entity second = CreatePiece(rig.world, PieceKind::Unpack, pxPoint(320.0, 160.0));
    CHECK(GeometryOf(pack)->inputs.size() == 8 && GeometryOf(pack)->outputs.size() == 1);
    CHECK(GeometryOf(first)->inputs.size() == 1 && GeometryOf(first)->outputs.size() == 8);
    constexpr int kValue = 0b10110010;
    std::vector<pixie::Entity> switches;
    const PieceGeometry packPins = *GeometryOf(pack);
    for (int bit = 0; bit < 8; ++bit) {
        const pxPoint pin = packPins.inputs[static_cast<std::size_t>(bit)].end;
        switches.push_back(adder::Port(rig, PieceKind::In, pxPoint(pin.x - 96.0, pin.y), std::format("I{}", bit)));
        switches.back().Get<Piece>().on = ((kValue >> bit) & 1) != 0;
        adder::Wire(rig, switches.back(), 0, pack, bit);
    }
    std::vector<pixie::Entity> lights;
    for (const pixie::Entity unpack : {first, second}) {
        const PieceGeometry pins = *GeometryOf(unpack);
        for (int bit = 0; bit < 8; ++bit) {
            const pxPoint pin = pins.outputs[static_cast<std::size_t>(bit)].end;
            lights.push_back(adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 96.0, pin.y), ""));
            adder::Wire(rig, unpack, bit, lights.back(), 0);
        }
    }
    const Pin out = *GeometryOf(pack)->Output();
    const pixie::Entity up = adder::Wire(rig, pack, 0, first, 0, {pxPoint(out.end.x + 48.0, -160.0)});
    adder::Wire(rig, pack, 0, second, 0, {pxPoint(out.end.x + 48.0, 160.0)});
    CHECK(up.Get<pixie::Path>().width > 3.0);
    CHECK(WireLanes(rig.world, up.Get<Wire>()) == 8);
    adder::Settle(rig, [] { return 0; });
    const auto read = [&](std::size_t from) {
        int value = 0;
        for (std::size_t bit = 0; bit < 8; ++bit) {
            value |= OutputOf(lights[from + bit]) ? 1 << bit : 0;
        }
        return value;
    };
    CHECK(read(0) == kValue && read(8) == kValue);
    // A change of one bit runs down the bus as one change of its value.
    switches[0].Get<Piece>().on = true;
    adder::Mark(switches[0]);
    adder::Settle(rig, [] { return 0; });
    CHECK(read(0) == (kValue | 1) && read(8) == (kValue | 1));

    // Widths must match: a bus of 8 into an unpack of 4, a bus into a gate, a wire into an unpack.
    const pixie::Entity narrow = CreatePiece(rig.world, PieceKind::Unpack, pxPoint(640.0, 0.0));
    narrow.Get<Piece>().inputs = 4;
    const pixie::Entity gate = CreatePiece(rig.world, PieceKind::And, pxPoint(640.0, 320.0));
    const std::vector<pxPoint> none;
    CHECK(CheckWire(rig.world, pack, narrow, 0, none, {}, 0) == WireProblem::Width);
    CHECK(CheckWire(rig.world, pack, gate, 0, none, {}, 0) == WireProblem::Width);
    CHECK(CheckWire(rig.world, switches[0], narrow, 0, none, {}, 0) == WireProblem::Width);
}

// + and - on a selected pack change its width; its bus, now of another width, goes.
TEST(APacksWidthChangesWithPlusAndMinus) {
    Rig rig;
    const pixie::Entity pack = rig.Place(PieceKind::Pack, pxPoint(0.0, 0.0));
    const pixie::Entity unpack = rig.Place(PieceKind::Unpack, pxPoint(256.0, 0.0));
    CHECK(pack && unpack && pack.Get<Piece>().inputs == 8);
    CreateWire(rig.world, pack, unpack, 0, {}, 0);
    CHECK(rig.WireCount() == 1);
    rig.Click(rig.Screen(pack.Get<pixie::Transform2D>().position));
    rig.Press(pixie::Key::Equal);
    CHECK(pack.Get<Piece>().inputs == 9 && GeometryOf(pack)->inputs.size() == 9);
    CHECK(rig.WireCount() == 0);
}

// A template with interface pieces at its top is a device: they go on its face, at full size, upright,
// laid out by kind (the keypad over the display, a third of its width, the switch beside it), and the
// rest stays sealed
// behind its box. A click on a key there reaches the sealed circuit, and the display there shows what
// comes; its power source is a switch, and no pin; nothing is selected or moved; its gear shows its
// circuit in its box in place of the face, and back.
TEST(ADeviceShowsItsFace) {
    Rig rig;
    const pixie::Entity keypad = CreatePiece(rig.world, PieceKind::Keypad, pxPoint(0.0, 0.0));
    const pixie::Entity display = CreatePiece(rig.world, PieceKind::Display, pxPoint(400.0, -300.0));
    display.Get<Piece>().label = "seg";
    const pixie::Entity power = CreatePiece(rig.world, PieceKind::Power, pxPoint(0.0, 400.0));
    power.Get<Piece>().label = "on";
    const pixie::Entity gate = adder::Gate(rig, PieceKind::And, pxPoint(240.0, 0.0));
    const pixie::Entity a = adder::Wire(rig, keypad, 1, gate, 0);
    const pixie::Entity b = adder::Wire(rig, power, 0, gate, 1);
    const pixie::Entity c = adder::Wire(rig, gate, 0, display, 0);
    const std::vector<pixie::Entity> parts = {keypad, display, power, gate, a, b, c};
    const pixie::Entity device = MakeChip(rig.world, parts, "pad", pxPoint(0.0, 0.0));
    CHECK(device.Get<Chip>().device);
    CHECK(keypad.Get<Inside>().face && display.Get<Inside>().face && power.Get<Inside>().face && !gate.Get<Inside>().face);
    CHECK(device.Get<Piece>().inputs == 0 && device.Get<Piece>().outputs == 0);
    rig.camera.SetCenter(pxPoint(0.0, 0.0));
    rig.camera.SetZoom(1.0);
    PlaceContents(rig.world, &rig.camera);
    CHECK(OnView(keypad) && OnView(display) && OnView(power) && !OnView(gate) && !OnView(a));
    CHECK(keypad.Get<Inside>().onFace && !gate.Get<Inside>().onFace);
    const pixie::Transform2D& box = device.Get<pixie::Transform2D>();
    CHECK(Near(keypad.Get<pixie::Transform2D>().position, BoxPoint(box, keypad.Get<Inside>().facePosition)));
    // The face inside the box, the keypad over the display and a third as wide, the switch to its right.
    const pxVec2 half = BoxHalfSize(device.Get<Piece>());
    for (const pixie::Entity face : {keypad, display}) {
        const pxPoint at = face.Get<Inside>().facePosition;
        const pxVec2 size = FaceHalfSize(face.Get<Piece>()) * face.Get<Inside>().faceScale;
        CHECK(at.x - size.x >= -half.x && at.x + size.x <= half.x && at.y - size.y >= -half.y && at.y + size.y <= half.y);
    }
    CHECK(keypad.Get<Inside>().facePosition.y < display.Get<Inside>().facePosition.y);
    const double keys = 2.0 * FaceHalfSize(keypad.Get<Piece>()).x * keypad.Get<Inside>().faceScale;
    CHECK(std::abs(keys - 2.0 * FaceHalfSize(display.Get<Piece>()).x * kFaceKeysShare) < 1e-6);
    CHECK(power.Get<Inside>().facePosition.x > keypad.Get<Inside>().facePosition.x);

    // Key 1 on the face, with the switch on: the display's a lights through the sealed AND.
    rig.Run(4);
    CHECK(!ArrivedAtPins(rig.world, display)[0]);
    PressKey(rig, keypad, 1);
    CHECK(keypad.Get<Piece>().value == 1 && rig.Game().Selection(rig.world).empty());
    CHECK(Near(keypad.Get<pixie::Transform2D>().position, BoxPoint(box, keypad.Get<Inside>().facePosition)));
    rig.Run(60);
    CHECK(ArrivedAtPins(rig.world, display)[0]);
    // The switch off: it goes dark.
    rig.Click(rig.Screen(power.Get<pixie::Transform2D>().position));
    CHECK(!power.Get<Piece>().on);
    rig.Run(60);
    CHECK(!ArrivedAtPins(rig.world, display)[0]);

    // The gear shows its circuit in its box, the keypad back in its place there; again, the face.
    const std::optional<Gear> gear = Sandbox::GearOf(device, rig.camera);
    CHECK(gear.has_value());
    if (!gear) {
        return;
    }
    rig.Click(rig.Screen(gear->at));
    PlaceContents(rig.world, &rig.camera);
    CHECK(!rig.Game().Viewing() && device.Get<Chip>().revealed && ChipOpen(device, rig.camera.Zoom()));
    CHECK(!keypad.Get<Inside>().onFace && OnView(keypad) && OnView(gate));
    const pixie::Transform2D content = ContentTransform(device);
    CHECK(Near(keypad.Get<pixie::Transform2D>().position, Compose(content, LocalTransform(keypad.Get<Inside>())).position));
    rig.Click(rig.Screen(gear->at));
    PlaceContents(rig.world, &rig.camera);
    CHECK(!device.Get<Chip>().revealed && keypad.Get<Inside>().onFace && !OnView(gate));

    // Shift keeps a device's aspect ratio; ordinary side drags resize axes independently.
    const pxVec2 boxHalf = BoxHalfSize(device.Get<Piece>());
    rig.Click(rig.Screen(BoxPoint(device.Get<pixie::Transform2D>(), pxPoint(0.0, -boxHalf.y + 8.0))));
    CHECK(rig.Game().Selection(rig.world).size() == 1);
    const std::optional<pxPoint> handle = Sandbox::ResizeHandle(device, rig.camera);
    CHECK(handle.has_value());
    if (handle) {
        const pxPoint opposite = BoxPoint(device.Get<pixie::Transform2D>(), pxPoint(-boxHalf.x, -boxHalf.y));
        rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), true);
        rig.DragTo(rig.Screen(*handle), rig.Screen(pxPoint(opposite.x + (handle->x - opposite.x) * 1.5, opposite.y + (handle->y - opposite.y) * 1.5)));
        rig.input.SetKey(static_cast<int>(pixie::Key::LeftShift), false);
        const double grown = device.Get<pixie::Transform2D>().scale.x;
        CHECK(grown > 1.4 && grown < 1.6 && std::abs(device.Get<pixie::Transform2D>().scale.y - grown) < 1e-9);
        CHECK(Near(BoxPoint(device.Get<pixie::Transform2D>(), pxPoint(-boxHalf.x, -boxHalf.y)), opposite));
        PlaceContents(rig.world, &rig.camera);
        CHECK(Near(keypad.Get<pixie::Transform2D>().position, BoxPoint(device.Get<pixie::Transform2D>(), keypad.Get<Inside>().facePosition)));
        CHECK(std::abs(keypad.Get<pixie::Transform2D>().scale.x - grown * keypad.Get<Inside>().faceScale) < 1e-9);
    }
}
