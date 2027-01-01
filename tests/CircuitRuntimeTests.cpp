#include "logic_circuit/Circuit.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <limits>
#include <source_location>
#include <sstream>
#include <stdexcept>

namespace {

using logic_circuit::Circuit;
using logic_circuit::EndpointId;
using logic_circuit::EndpointKind;

void Check(bool condition, std::source_location location = std::source_location::current()) {
    if (condition) return;
    throw std::runtime_error("Circuit runtime check failed at line " + std::to_string(location.line()));
}

std::string Read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(std::string("Could not open ") + path);
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

EndpointId Find(const Circuit& circuit, std::string_view label, EndpointKind kind) {
    for (const auto& endpoint : circuit.Endpoints()) {
        if (endpoint.label == label && endpoint.kind == kind) return endpoint.id;
    }
    throw std::runtime_error("Could not find endpoint " + std::string(label));
}

bool High(const Circuit& circuit, EndpointId id) {
    std::array<std::uint8_t, 1> values{};
    Check(circuit.ReadSignals(id, values));
    return values[0] != 0;
}

void FullAdder(const std::string& half, const std::string& full) {
    const std::string bundle = R"({
        "format":"logic-circuit-bundle","version":1,"root":"full adder",
        "circuits":{"half adder":)" + half + R"(,"full adder":)" + full + "}}";
    const std::string incompleteBundle = R"({
        "format":"logic-circuit-bundle","version":1,"root":"full adder","circuits":{"full adder":)" + full + "}}";

    Circuit circuit;
    Circuit independent;
    Check(static_cast<bool>(circuit.LoadBundle(bundle)));
    Check(static_cast<bool>(independent.LoadBundle(bundle)));
    Check(circuit.Endpoints().size() == 5);
    const auto a = Find(circuit, "A", EndpointKind::Switch);
    const auto b = Find(circuit, "B", EndpointKind::Switch);
    const auto carryIn = Find(circuit, "Cin", EndpointKind::Switch);
    const auto sum = Find(circuit, "S", EndpointKind::Indicator);
    const auto carryOut = Find(circuit, "Cout", EndpointKind::Indicator);
    const auto independentSum = Find(independent, "S", EndpointKind::Indicator);
    Check(independent.Step());
    Check(circuit.Step());
    Check(!circuit.Step(-1) && !circuit.Step(1, 0.0));
    Check(!circuit.Step(1, std::numeric_limits<double>::infinity()));

    Check(circuit.SetSwitch(a, true));
    Check(circuit.Step(0));
    Check(!High(circuit, sum));
    Check(circuit.Step());
    Check(!High(circuit, sum));
    Check(circuit.Step(180));
    Check(High(circuit, sum));
    Check(!High(independent, independentSum));
    Check(!circuit.SetSwitch(sum, true));
    Check(!circuit.LoadBundle(incompleteBundle));
    Check(High(circuit, sum));

    for (int bits = 0; bits < 8; ++bits) {
        const bool av = (bits & 1) != 0;
        const bool bv = (bits & 2) != 0;
        const bool cv = (bits & 4) != 0;
        Check(circuit.SetSwitch(a, av));
        Check(circuit.SetSwitch(b, bv));
        Check(circuit.SetSwitch(carryIn, cv));
        Check(circuit.Step(180));
        const int total = static_cast<int>(av) + static_cast<int>(bv) + static_cast<int>(cv);
        Check(High(circuit, sum) == (total % 2 != 0));
        Check(High(circuit, carryOut) == (total >= 2));
    }

    Check(static_cast<bool>(circuit.LoadBundle(bundle)));
    Check(!circuit.SetSwitch(a, true));
    Check(circuit.Step());
    Check(!High(circuit, Find(circuit, "S", EndpointKind::Indicator)));
}

void Devices() {
    constexpr std::string_view scene = R"({
        "format":"pixie-scene","version":1,"seed":1,"entities":[
            {"id":"0000000000000001","components":{
                "Transform2D":{"v":1,"position":[0,0],"rotation":0,"scale":[1,1]},
                "Piece":{"v":1,"kind":"Button","inputs":0,"label":"Start"}}},
            {"id":"0000000000000002","components":{
                "Transform2D":{"v":1,"position":[192,0],"rotation":0,"scale":[1,1]},
                "Piece":{"v":1,"kind":"Display8","inputs":84,"label":"Panel"}}},
            {"id":"0000000000000003","components":{
                "Transform2D":{"v":1,"position":[0,0],"rotation":0,"scale":[1,1]},
                "Path":{"v":1,"points":[]},
                "Wire":{"v":1,"from":"0000000000000001","to":"0000000000000002","toPin":83,"bends":[],"fromPin":0}}},
            {"id":"0000000000000004","components":{
                "Transform2D":{"v":1,"position":[0,128],"rotation":0,"scale":[1,1]},
                "Piece":{"v":1,"kind":"Keypad","inputs":0,"label":"Keys"}}},
            {"id":"0000000000000005","components":{
                "Transform2D":{"v":1,"position":[0,256],"rotation":0,"scale":[1,1]},
                "Piece":{"v":1,"kind":"Pinpad","inputs":0,"label":"Digits"}}}
        ]
    })";
    Circuit circuit;
    Check(static_cast<bool>(circuit.LoadScene(scene)));
    const auto button = Find(circuit, "Start", EndpointKind::Button);
    const auto display = Find(circuit, "Panel", EndpointKind::NumericDisplay);
    const auto keypad = Find(circuit, "Keys", EndpointKind::Keypad);
    const auto pinpad = Find(circuit, "Digits", EndpointKind::Pinpad);
    Check(circuit.SetButtonHeld(button, true));
    Check(circuit.Step(60));
    std::array<std::uint8_t, 84> pins{};
    Check(circuit.ReadSignals(display, pins));
    Check(pins.front() == 0 && pins.back() == 1);
    Check(circuit.SetButtonHeld(button, false));
    Check(circuit.Step(120));
    Check(circuit.ReadSignals(display, pins));
    Check(pins.back() == 0);
    pins.front() = 9;
    Check(!circuit.ReadSignals(display, std::span(pins).first(83)));
    Check(pins.front() == 9);
    Check(circuit.SetKeypadKey(keypad, 9) && circuit.SetKeypadKey(keypad, -1));
    Check(!circuit.SetKeypadKey(keypad, 10));
    Check(circuit.PressPinpadKey(pinpad, logic_circuit::kPinpadConfirm));
    Check(circuit.PressPinpadKey(pinpad, logic_circuit::kPinpadClear));
    Check(!circuit.PressPinpadKey(pinpad, -1));
    for (int i = 0; i < 30; ++i) Check(circuit.PressPinpadKey(pinpad, 1));
    Check(!circuit.PressPinpadKey(pinpad, 1));
    Check(!circuit.LoadScene("{"));
    Check(circuit.SetButtonHeld(button, true));
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Expected the half-adder and full-adder fixture paths.");
        FullAdder(Read(argv[1]), Read(argv[2]));
        Devices();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
