#include "CalculatorDemo.hpp"
#include "Check.hpp"

#include <filesystem>
#include <format>
#include <map>
#include <vector>

namespace {

std::filesystem::path Folder() {
    return TemplatesFolder("LogicSandbox");
}

bool Built() {
    static const bool built = adder::BuildEvery(Folder()) && codec::BuildEvery(Folder()) && memory::BuildEvery(Folder()) &&
                              calculator::BuildCalculatorTemplates(Folder());
    return built;
}

// Presses `keys` on the pinpad, one after the other, and waits until they are all sent and settled.
bool Type(Rig& rig, pixie::Entity pinpad, const std::vector<int>& keys) {
    for (const int key : keys) {
        PressPinpad(pinpad, key);
    }
    return calculator::Settle(rig, pinpad);
}

} // namespace

// A digit's press raises its D, then K, then lowers K, then D; OK raises OK, then pulses CLR; C pulses
// CLR.
TEST(APinpadSendsAPressInSteps) {
    CHECK(PinpadSteps(5) == 3 && PinpadSteps(kPinpadOk) == 3 && PinpadSteps(kPinpadClear) == 1);
    const auto on = [](int key, int phase, std::size_t output) -> bool { return PinpadOutputs(key, phase)[output]; };
    CHECK(on(5, 1, 5) && !on(5, 1, kPinpadK));
    CHECK(on(5, 2, 5) && on(5, 2, kPinpadK));
    CHECK(on(5, 3, 5) && !on(5, 3, kPinpadK));
    CHECK(PinpadOutputs(5, 0) == std::vector<bool>(13, false));
    CHECK(on(kPinpadOk, 1, kPinpadOkOut) && !on(kPinpadOk, 1, kPinpadClr));
    CHECK(!on(kPinpadOk, 2, kPinpadOkOut) && !on(kPinpadOk, 2, kPinpadClr));
    CHECK(on(kPinpadOk, 3, kPinpadClr));
    CHECK(on(kPinpadClear, 1, kPinpadClr));
    for (int key = 0; key <= kPinpadClear; ++key) {
        CHECK(PinpadKeyAt(PinpadKey(key).center) == key);
    }
}

// Digits typed on the pinpad come in at the right of the display, the older ones moving left; C clears
// them, and so does OK when it is done; past nine digits, the oldest go out at the left.
TEST(TypedDigitsShowOnTheDisplay) {
    CHECK(Built());
    Rig rig;
    const calculator::Demo demo = calculator::BuildDemo(rig, Folder());
    CHECK(demo.entry);
    CHECK(crossbar::Crossings(rig.world) == 0);
    CHECK(Type(rig, demo.pinpad, {kPinpadClear}) && calculator::Shown(rig, demo.display) == 0);
    CHECK(Type(rig, demo.pinpad, {1, 2, 3}));
    CHECK(calculator::Shown(rig, demo.display) == 123);
    CHECK(Type(rig, demo.pinpad, {kPinpadOk}) && calculator::Shown(rig, demo.display) == 0);
    CHECK(Type(rig, demo.pinpad, {1, 9, 8, 7, 6, 5, 4, 3, 2, 1}));
    CHECK(calculator::Shown(rig, demo.display) == 987654321);
    CHECK(Type(rig, demo.pinpad, {kPinpadClear}) && calculator::Shown(rig, demo.display) == 0);
}

// The calculator's templates are built with no two wires from different outputs touching.
TEST(TheCalculatorsTemplatesAreBuilt) {
    CHECK(Built());
    for (const std::string_view name : calculator::kNames) {
        CHECK(std::filesystem::exists(Folder() / (std::string(name) + ".json")));
    }
}

// The accumulator makes E * 10 + d at each rising K: typing 1, 2, 3 makes 123, in binary; nine digits
// fit its 32 bits; CLR clears it.
TEST(TheAccumulatorTypesInBinary) {
    CHECK(Built());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, calculator::kAccumulator, Folder(), pxPoint(0.0, 0.0));
    CHECK(chip);
    const PieceGeometry geometry = *GeometryOf(chip);
    const ChipPorts ports = PortsOf(rig.world, chip);
    std::map<std::string, pixie::Entity> in;
    std::vector<pixie::Entity> lights;
    for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
        const pxPoint pin = geometry.inputs[i].end;
        const std::string label = ports.inputs[i].Get<Piece>().label;
        in[label] = adder::Port(rig, PieceKind::In, pxPoint(pin.x - 96.0, pin.y), label);
        adder::Wire(rig, in[label], 0, chip, static_cast<int>(i));
    }
    for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
        const pxPoint pin = geometry.outputs[i].end;
        lights.push_back(adder::Port(rig, PieceKind::Out, pxPoint(pin.x + 96.0, pin.y), ""));
        adder::Wire(rig, chip, static_cast<int>(i), lights.back(), 0);
    }
    CHECK(in.size() == 6 && lights.size() == 32);
    const auto set = [&](const std::string& label, bool on) {
        in.at(label).Get<Piece>().on = on;
        adder::Mark(in.at(label));
        adder::Settle(rig, [] { return 0; }, 400000);
    };
    const auto value = [&] {
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < lights.size(); ++i) {
            v |= OutputOf(lights[i]) ? std::uint64_t{1} << i : 0;
        }
        return v;
    };
    set("CLR", true);
    set("CLR", false);
    CHECK(value() == 0);
    std::uint64_t expected = 0;
    for (const int digit : {1, 2, 3, 4, 5, 6, 7, 8, 9}) {
        for (int bit = 0; bit < 4; ++bit) {
            set(std::format("d{}", bit), ((digit >> bit) & 1) != 0);
        }
        set("K", true);
        set("K", false);
        expected = expected * 10 + static_cast<std::uint64_t>(digit);
        CHECK(value() == expected);
    }
    set("CLR", true);
    set("CLR", false);
    CHECK(value() == 0);
}

// The calculator: two numbers typed, each kept by OK in slot A, then slot B, shown on their displays in
// decimal and on their lights in binary; the number being typed is cleared by OK; a tenth digit is
// refused; AC clears the slots, and the next OK goes to A again.
TEST(TheCalculatorKeepsTwoNumbers) {
    CHECK(Built());
    Rig rig;
    const calculator::Calculator calc = calculator::BuildCalculator(rig, Folder());
    CHECK(calc.built);
    if (!calc.built) {
        return;
    }
    CHECK(crossbar::Crossings(rig.world, true) == 0);
    const auto bits = [](const std::vector<pixie::Entity>& lights) {
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < lights.size(); ++i) {
            v |= OutputOf(lights[i]) ? std::uint64_t{1} << i : 0;
        }
        return v;
    };
    const auto clearAll = [&] {
        HoldButton(calc.ac, true);
        rig.Run(2);
        HoldButton(calc.ac, false);
        return calculator::Settle(rig, calc.pinpad, 400000);
    };
    CHECK(clearAll());
    CHECK(Type(rig, calc.pinpad, {kPinpadClear}));
    CHECK(calculator::Shown(rig, calc.displayA) == 0 && calculator::Shown(rig, calc.displayB) == 0 && bits(calc.lightsA) == 0);
    CHECK(Type(rig, calc.pinpad, {1, 2, 3}));
    CHECK(calculator::Shown(rig, calc.entry) == 123);
    CHECK(Type(rig, calc.pinpad, {kPinpadOk}));
    CHECK(calculator::Shown(rig, calc.entry) == 0);
    CHECK(calculator::Shown(rig, calc.displayA) == 123 && bits(calc.lightsA) == 123);
    CHECK(Type(rig, calc.pinpad, {4, 5, 6, 7, 8, 9, 1, 2, 3, 4}));
    // The tenth digit, 4, is refused.
    CHECK(calculator::Shown(rig, calc.entry) == 456789123);
    CHECK(Type(rig, calc.pinpad, {kPinpadOk}));
    CHECK(calculator::Shown(rig, calc.displayB) == 456789123 && bits(calc.lightsB) == 456789123);
    CHECK(calculator::Shown(rig, calc.displayA) == 123 && calculator::Shown(rig, calc.entry) == 0);
    // Compute: the sum on lights S0..S31 and on the 10-digit display.
    const auto compute = [&] {
        HoldButton(calc.compute, true);
        rig.Run(2);
        HoldButton(calc.compute, false);
        return calculator::Settle(rig, calc.pinpad, 400000);
    };
    CHECK(compute());
    CHECK(bits(calc.lightsS) == 456789246 && !OutputOf(calc.negative) && calculator::ShownSigned(rig, calc.result) == 456789246);
    // SUB on: A - B, below 0 here, its size on S0..S31, NEG lit, and a minus on the display.
    const auto subtract = [&](bool on) {
        calc.sub.Get<Piece>().on = on;
        adder::Mark(calc.sub);
        return compute();
    };
    CHECK(subtract(true));
    CHECK(bits(calc.lightsS) == 456789000 && OutputOf(calc.negative) && calculator::ShownSigned(rig, calc.result) == -456789000);
    CHECK(clearAll());
    CHECK(calculator::Shown(rig, calc.displayA) == 0 && bits(calc.lightsB) == 0 && calculator::ShownSigned(rig, calc.result) == 0);
    CHECK(Type(rig, calc.pinpad, {7, kPinpadOk}));
    CHECK(calculator::Shown(rig, calc.displayA) == 7 && calculator::Shown(rig, calc.displayB) == 0);
    CHECK(compute());
    CHECK(calculator::ShownSigned(rig, calc.result) == 7 && !OutputOf(calc.negative));
    // The largest sum, 999999999 + 999999999, takes ten digits.
    CHECK(Type(rig, calc.pinpad, {9, 9, 9, 9, 9, 9, 9, 9, 9, kPinpadOk, 9, 9, 9, 9, 9, 9, 9, 9, 9, kPinpadOk}));
    CHECK(subtract(false));
    CHECK(calculator::ShownSigned(rig, calc.result) == 1999999998);
}

// The calculator as a device: its pinpad, AC, SUB, compute, and four displays on its face, the pinpad on
// top, centered over the widest display and a third as wide, the buttons beside it, and the displays
// in a column under them (entry, A, B, the result), right-justified; nothing else shows,
// and it has no pin. Typed and computed through its face by clicks: 12 - 34 = -22.
TEST(TheCalculatorDeviceWorksFromItsFace) {
    CHECK(Built());
    Rig rig;
    const calculator::CalculatorDevice made = calculator::BuildCalculatorDevice(rig, Folder());
    CHECK(made.device && made.device.Get<Chip>().device);
    if (!made.device) {
        return;
    }
    const calculator::Calculator& calc = made.parts;
    CHECK(made.device.Get<Piece>().inputs == 0 && made.device.Get<Piece>().outputs == 0);
    rig.camera.SetCenter(made.device.Get<pixie::Transform2D>().position);
    rig.camera.SetZoom(0.3);
    PlaceContents(rig.world, &rig.camera);
    for (const pixie::Entity e : {calc.pinpad, calc.ac, calc.compute, calc.sub, calc.entry, calc.displayA, calc.displayB, calc.result}) {
        CHECK(e.Get<Inside>().onFace && OnView(e));
    }
    CHECK(!OnView(calc.lightsA.front()) && !OnView(calc.negative));
    const auto y = [](pixie::Entity e) { return e.Get<Inside>().facePosition.y; };
    CHECK(y(calc.pinpad) < y(calc.entry) && y(calc.entry) < y(calc.displayA) && y(calc.displayA) < y(calc.displayB) &&
          y(calc.displayB) < y(calc.result));
    const double widest = 2.0 * FaceHalfSize(calc.result.Get<Piece>()).x;
    CHECK(std::abs(2.0 * FaceHalfSize(calc.pinpad.Get<Piece>()).x * calc.pinpad.Get<Inside>().faceScale - widest / 3.0) < 1e-6);
    CHECK(std::abs(calc.pinpad.Get<Inside>().facePosition.x - calc.result.Get<Inside>().facePosition.x) < 1e-6);
    // The narrower displays right-justified on the result's.
    const auto right = [](pixie::Entity e) { return e.Get<Inside>().facePosition.x + FaceHalfSize(e.Get<Piece>()).x; };
    CHECK(std::abs(right(calc.entry) - right(calc.result)) < 1e-6 && std::abs(right(calc.displayA) - right(calc.result)) < 1e-6);
    CHECK(y(calc.ac) < y(calc.sub) && y(calc.sub) < y(calc.compute));
    const auto click = [&](pixie::Entity e) { rig.Click(rig.Screen(e.Get<pixie::Transform2D>().position)); };
    const auto key = [&](int k) { rig.Click(rig.Screen(BoxPoint(calc.pinpad.Get<pixie::Transform2D>(), PinpadKey(k).center))); };
    // AC, and the keys at once: they wait while AC is up, though the sealed circuit settles at once.
    click(calc.ac);
    for (const int k : {1, 2, kPinpadOk, 3, 4, kPinpadOk}) {
        key(k);
    }
    CHECK(calculator::Settle(rig, calc.pinpad, 400000));
    CHECK(calculator::Shown(rig, calc.displayA) == 12 && calculator::Shown(rig, calc.displayB) == 34);
    click(calc.sub);
    CHECK(calc.sub.Get<Piece>().on && rig.Game().Selection(rig.world).empty());
    click(calc.compute);
    CHECK(calculator::Settle(rig, calc.pinpad, 400000));
    CHECK(calculator::ShownSigned(rig, calc.result) == -22);
}

// "add 3" adds 3 to each digit of 5 or more, and leaves 0 to 4 as they are.
TEST(AnAddThreeCellAddsThreeFromFive) {
    CHECK(Built());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, calculator::kAdd3, Folder(), pxPoint(0.0, 0.0));
    CHECK(chip);
    const PieceGeometry geometry = *GeometryOf(chip);
    CHECK(geometry.inputs.size() == 4 && geometry.outputs.size() == 4);
    std::vector<pixie::Entity> in;
    std::vector<pixie::Entity> out;
    for (int bit = 0; bit < 4; ++bit) {
        const pxPoint from = geometry.inputs[static_cast<std::size_t>(bit)].end;
        in.push_back(adder::Port(rig, PieceKind::In, pxPoint(from.x - 96.0, from.y), ""));
        adder::Wire(rig, in.back(), 0, chip, bit);
        const pxPoint to = geometry.outputs[static_cast<std::size_t>(bit)].end;
        out.push_back(adder::Port(rig, PieceKind::Out, pxPoint(to.x + 96.0, to.y), ""));
        adder::Wire(rig, chip, bit, out.back(), 0);
    }
    for (int digit = 0; digit <= 9; ++digit) {
        for (int bit = 0; bit < 4; ++bit) {
            in[static_cast<std::size_t>(bit)].Get<Piece>().on = ((digit >> bit) & 1) != 0;
            adder::Mark(in[static_cast<std::size_t>(bit)]);
        }
        const int got = adder::Settle(rig, [&] {
            int value = 0;
            for (int bit = 0; bit < 4; ++bit) {
                value |= OutputOf(out[static_cast<std::size_t>(bit)]) ? 1 << bit : 0;
            }
            return value;
        });
        CHECK(got == (digit >= 5 ? digit + 3 : digit));
    }
}

// "binary to bcd 32" turns 32 bits into their 10 digits, digit by digit.
TEST(BinaryToBcdGivesTheDigits) {
    CHECK(Built());
    Rig rig;
    const pixie::Entity chip = adder::Place(rig, calculator::kDabble, Folder(), pxPoint(0.0, 0.0));
    CHECK(chip);
    const PieceGeometry geometry = *GeometryOf(chip);
    CHECK(geometry.inputs.size() == 32 && geometry.outputs.size() == 40);
    std::vector<pixie::Entity> in;
    std::vector<pixie::Entity> out;
    for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
        const pxPoint from = geometry.inputs[i].end;
        in.push_back(adder::Port(rig, PieceKind::In, pxPoint(from.x - 96.0, from.y), ""));
        adder::Wire(rig, in.back(), 0, chip, static_cast<int>(i));
    }
    for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
        const pxPoint to = geometry.outputs[i].end;
        out.push_back(adder::Port(rig, PieceKind::Out, pxPoint(to.x + 96.0, to.y), ""));
        adder::Wire(rig, chip, static_cast<int>(i), out.back(), 0);
    }
    for (const std::uint64_t number : {0ull, 9ull, 10ull, 99ull, 4096ull, 123456789ull, 1999999998ull, 4294967295ull}) {
        for (int i = 0; i < 32; ++i) {
            in[static_cast<std::size_t>(i)].Get<Piece>().on = ((number >> i) & 1) != 0;
            adder::Mark(in[static_cast<std::size_t>(i)]);
        }
        adder::Settle(rig, [] { return 0; }, 100000);
        long long value = 0;
        for (int digit = 9; digit >= 0; --digit) {
            int d = 0;
            for (int bit = 0; bit < 4; ++bit) {
                d |= OutputOf(out[static_cast<std::size_t>(4 * digit + bit)]) ? 1 << bit : 0;
            }
            value = value * 10 + d;
        }
        CHECK(value == static_cast<long long>(number));
    }
}
