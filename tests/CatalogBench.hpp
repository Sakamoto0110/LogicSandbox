#pragma once

#include "Adder.hpp"
#include "Catalog.hpp"
#include "Check.hpp"

#include <map>
#include <string>

namespace catalog_test {
// Connect actual player switches to the public input pins of an ordinary library chip.
struct Bench {
    Rig rig;
    pixie::Entity chip;
    std::map<std::string, pixie::Entity> inputs;
    std::map<std::string, int> outputs;

    explicit Bench(std::string name) {
        const auto placed = PlaceTemplate(rig.world, rig.types, CatalogFolder() / "chips" / (name + ".json"), {0, 0});
        CHECK(placed.size() == 1);
        if (placed.empty()) return;
        chip = placed[0];
        const auto ports = PortsOf(rig.world, chip);
        for (int i = 0; i < static_cast<int>(ports.inputs.size()); ++i) {
            auto label = ports.inputs[i].Get<Piece>().label;
            const auto toggle = adder::Port(rig, PieceKind::In, {-600, i * 96.0}, label);
            inputs.emplace(label, toggle);
            CHECK(adder::Wire(rig, toggle, 0, chip, i));
        }
        for (int i = 0; i < static_cast<int>(ports.outputs.size()); ++i)
            outputs.emplace(ports.outputs[i].Get<Piece>().label, i);
        Settle();
    }
    void Settle() {
        adder::Settle(rig, [] { return 0; }, 3000);
        CHECK(adder::Quiet(rig));
    }
    void Set(const std::string& label, bool on) {
        if (!inputs.contains(label)) { CHECK(false); return; }
        const auto e = inputs.at(label);
        e.Get<Piece>().on = on;
        MarkPieceDirty(e);
    }
    void Word(std::string_view prefix, int value, int bits = 4) {
        for (int bit = 0; bit < bits; ++bit) Set(std::format("{}{}", prefix, bit), (value & (1 << bit)) != 0);
    }
    void Pulse(const std::string& label) {
        Set(label, true); Settle();
        Set(label, false); Settle();
    }
    bool Read(const std::string& name) {
        if (!outputs.contains(name)) { CHECK(false); return false; }
        return OutputOf(chip, outputs.at(name));
    }
    int Value(std::string_view prefix = "Q", int bits = 4) {
        int value = 0;
        for (int bit = 0; bit < bits; ++bit)
            if (Read(std::format("{}{}", prefix, bit))) value |= 1 << bit;
        return value;
    }
};
} // namespace catalog_test
