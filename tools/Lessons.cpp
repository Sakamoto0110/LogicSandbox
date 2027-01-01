// Regenerate the small teaching circuits in a new directory, without using the player's library.
// logic-lessons <starter directory> <new output directory>
#include "Adder.hpp"
#include "Library.hpp"

#include <array>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using E = pixie::Entity;
using K = PieceKind;

// A pin is a real output of a piece in the editor. Each lesson is built once with the same
// pieces, wires and nested chips a player can place. There are no special simulation rules.
struct Signal {
    E piece;
    int pin;
    Signal(E p, int index = 0) : piece(p), pin(index) {}
};

struct Circuit {
    Rig rig;
    fs::path folder;
    explicit Circuit(const fs::path& path) : folder(path) {}

    E Part(K kind, double x, double y, std::string label = {}) {
        return adder::Port(rig, kind, {x, y}, std::move(label));
    }
    E Input(std::string label, double x, double y) { return Part(K::In, x, y, std::move(label)); }
    void Connect(Signal from, E to, int input, std::vector<pxPoint> bends = {}) {
        if (!adder::Wire(rig, from.piece, from.pin, to, input, std::move(bends)))
            throw std::runtime_error("Could not wire " + to.Get<Piece>().label);
    }
    void Via(Signal from, E to, int input, double x) {
        const auto a = GeometryOf(from.piece)->outputs.at(from.pin).end;
        const auto b = GeometryOf(to)->inputs.at(input).end;
        Connect(from, to, input, {{x, a.y}, {x, b.y}});
    }
    void Output(std::string label, Signal source, double x, double y) {
        Connect(source, Part(K::Out, x, y, std::move(label)), 0);
    }
    E Gate(K kind, double x, double y, std::initializer_list<Signal> inputs) {
        auto e = Part(kind, x, y);
        e.Get<Piece>().inputs = static_cast<int>(inputs.size());
        int i = 0;
        for (auto from : inputs) Connect(from, e, i++);
        return e;
    }
    E Chip(std::string_view name, double x, double y, double width = 208) {
        auto chip = adder::Place(rig, name, folder / "chips", {x, y});
        if (!chip) throw std::runtime_error("Missing " + std::string(name));
        ResizeChip(rig.world, chip, width, std::max(96.0, 64.0 + 24.0 *
            std::max(chip.Get<Piece>().inputs, chip.Get<Piece>().outputs)));
        return chip;
    }
    void Save(std::string_view name, bool whole = false) {
        const auto selected = whole ? std::vector<E>{} : adder::TopPieces(rig);
        // Only publish the root. Saving a nested instance can also emit copies of dependencies.
        const auto scratch = folder / "scratch";
        const auto report = SaveToLibrary(rig.world, rig.types, selected, name, scratch);
        if (!report.ok) throw std::runtime_error(report.message);
        const auto file = LibraryFile(scratch, name);
        fs::copy_file(file, folder / (whole ? "circuits" : "chips") / file.filename(), fs::copy_options::overwrite_existing);
        std::cout << name << '\n';
    }
};

void Routing(const fs::path& root) {
    {
        Circuit c(root);
        const auto a = c.Input("A", -400, -112), b = c.Input("B", -400, 0), s = c.Input("S", -400, 128);
        const auto ns = c.Gate(K::Not, -224, 128, {s});
        const auto low = c.Gate(K::And, -32, -112, {a, ns});
        const auto high = c.Gate(K::And, -32, 48, {b, s});
        c.Output("Y", c.Gate(K::Or, 144, -32, {low, high}), 320, -32);
        c.Save("mux 2");
    }
    {
        Circuit c(root);
        const auto d = c.Input("D", -352, -64), s = c.Input("S", -352, 96);
        const auto ns = c.Gate(K::Not, -192, 96, {s});
        c.Output("Y0", c.Gate(K::And, 16, -80, {d, ns}), 240, -80);
        c.Output("Y1", c.Gate(K::And, 16, 80, {d, s}), 240, 80);
        c.Save("demux 2");
    }
    {
        Circuit c(root);
        const auto a = c.Input("A0", -416, -128), b = c.Input("A1", -416, 128);
        const auto na = c.Gate(K::Not, -256, -80, {a}), nb = c.Gate(K::Not, -256, 80, {b});
        for (int i = 0; i < 4; ++i) {
            const double y = i * 112.0 - 168;
            const auto line = c.Gate(K::And, 32, y, {i & 1 ? a : na, i & 2 ? b : nb});
            c.Output(std::format("Y{}", i), line, 256, y);
        }
        c.Save("decoder 2 to 4");
    }
    {
        Circuit c(root);
        const auto lo = c.Chip("mux 2", -128, -144), hi = c.Chip("mux 2", -128, 80);
        const auto out = c.Chip("mux 2", 224, -32);
        for (int i = 0; i < 4; ++i)
            c.Connect(c.Input(std::format("D{}", i), -448, -192 + i * 96), i < 2 ? lo : hi, i % 2);
        const auto s = c.Input("S0", -448, 208);
        c.Connect(s, lo, 2); c.Connect(s, hi, 2);
        c.Connect(lo, out, 0); c.Connect(hi, out, 1);
        c.Connect(c.Input("S1", -448, 288), out, 2);
        c.Output("Y", out, 480, -32);
        c.Save("mux 4");
    }
}

void Arithmetic(const fs::path& root) {
    {
        Circuit c(root);
        const auto a = c.Input("A", -352, -96), b = c.Input("B", -352, 96);
        const auto na = c.Gate(K::Not, -192, -176, {a}), nb = c.Gate(K::Not, -192, 176, {b});
        c.Output("LT", c.Gate(K::And, 32, -144, {na, b}), 256, -144);
        c.Output("EQ", c.Gate(K::Xnor, 32, 0, {a, b}), 256, 0);
        c.Output("GT", c.Gate(K::And, 32, 144, {a, nb}), 256, 144);
        c.Save("compare 1");
    }
    {
        Circuit c(root);
        const auto a = c.Input("A", -352, -96), b = c.Input("B", -352, 96);
        const auto na = c.Gate(K::Not, -176, 32, {a});
        c.Output("D", c.Gate(K::Xor, 16, -96, {a, b}), 240, -96);
        c.Output("Borrow", c.Gate(K::And, 16, 96, {na, b}), 240, 96);
        c.Save("half subtractor");
    }
    {
        Circuit c(root);
        const auto low = c.Chip("half subtractor", -160, -80);
        const auto high = c.Chip("half subtractor", 128, -16);
        c.Connect(c.Input("A", -432, -144), low, 0);
        c.Connect(c.Input("B", -432, -48), low, 1);
        c.Connect(low, high, 0);
        c.Connect(c.Input("Bin", -432, 64), high, 1);
        const auto borrow = c.Gate(K::Or, 336, 128, {{low, 1}, {high, 1}});
        c.Output("D", high, 528, -64);
        c.Output("Bout", borrow, 528, 128);
        c.Save("full subtractor");
    }
    {
        Circuit c(root);
        const auto sub = c.Input("SUB", -464, -384), add = c.Chip("adder 4", 160, 0, 240);
        c.Connect(sub, add, 0);
        for (int i = 0; i < 4; ++i) {
            const auto a = c.Input(std::format("A{}", i), -464, -304 + i * 176);
            const auto b = c.Input(std::format("B{}", i), -464, -224 + i * 176);
            c.Connect(a, add, 1 + 2 * i);
            c.Connect(c.Gate(K::Xor, -176, -224 + i * 176, {b, sub}), add, 2 + 2 * i);
            c.Output(std::format("S{}", i), {add, i}, 464, -160 + i * 80);
        }
        c.Output("Cout", {add, 4}, 464, 160);
        c.Save("add sub 4");
    }
}

void Storage(const fs::path& root) {
    {
        Circuit c(root);
        const auto j = c.Input("J", -496, -144), k = c.Input("K", -496, 0);
        const auto ff = c.Chip("dff", 208, 0);
        const auto nk = c.Gate(K::Not, -352, 0, {k});
        const auto set = c.Gate(K::And, -176, -144, {j, {ff, 1}});
        const auto hold = c.Gate(K::And, -176, 16, {nk, ff});
        c.Connect(c.Gate(K::Or, 0, -64, {set, hold}), ff, 0);
        c.Connect(c.Input("CLK", -496, 176), ff, 1);
        c.Connect(c.Input("CLR", -496, 256), ff, 2);
        c.Output("Q", ff, 448, -64); c.Output("nQ", {ff, 1}, 448, 64);
        c.Save("jk flip-flop");
    }
    {
        Circuit c(root);
        const auto load = c.Input("LOAD", -496, 384);
        const auto reg = c.Chip("register 4", 176, 0, 240);
        for (int bit = 0; bit < 4; ++bit) {
            const double y = bit * 192 - 288;
            const auto mux = c.Chip("mux 2", -176, y);
            // A disabled write feeds Q back to D. The clock itself is never gated.
            c.Connect({reg, bit}, mux, 0, {{368, y - 80}, {-336, y - 80}});
            c.Connect(c.Input(std::format("D{}", bit), -496, y), mux, 1);
            c.Connect(load, mux, 2);
            c.Connect(mux, reg, bit);
            c.Output(std::format("Q{}", bit), {reg, bit}, 512, bit * 80 - 120);
        }
        c.Connect(c.Input("CLK", -496, 464), reg, 4);
        c.Connect(c.Input("CLR", -496, 544), reg, 5);
        c.Save("load register 4");
    }
    {
        Circuit c(root);
        const auto a0 = c.Input("A0", -768, -592), a1 = c.Input("A1", -768, -496);
        const auto decode = c.Chip("decoder 2 to 4", -480, -544);
        c.Connect(a0, decode, 0); c.Connect(a1, decode, 1);
        std::array<E, 4> data, read;
        for (int bit = 0; bit < 4; ++bit) {
            data[bit] = c.Input(std::format("D{}", bit), -768, -256 + bit * 112);
            read[bit] = c.Chip("mux 4", 496, -480 + 320 * bit);
            c.Connect(a0, read[bit], 4); c.Connect(a1, read[bit], 5);
            c.Output(std::format("Q{}", bit), read[bit], 784, -480 + 320 * bit);
        }
        const auto we = c.Input("WE", -768, 288);
        const auto clock = c.Input("CLK", -768, 400), clear = c.Input("CLR", -768, 512);
        for (int word = 0; word < 4; ++word) {
            const double y = word * 320 - 480;
            const auto reg = c.Chip("load register 4", 48, y, 256);
            for (int bit = 0; bit < 4; ++bit) {
                c.Connect(data[bit], reg, bit);
                c.Connect({reg, bit}, read[bit], word);
            }
            c.Connect(c.Gate(K::And, -240, y + 48, {{decode, word}, we}), reg, 4);
            c.Connect(clock, reg, 5); c.Connect(clear, reg, 6);
        }
        c.Save("ram 4x4");
    }
    {
        Circuit c(root);
        const auto decode = c.Chip("decoder 2 to 4", -176, 0);
        c.Connect(c.Input("A0", -416, -64), decode, 0);
        c.Connect(c.Input("A1", -416, 64), decode, 1);
        // The wiring encodes words 0011, 0101, 1010, 1100 at addresses 0 through 3.
        constexpr int lines[][2] = {{0, 1}, {0, 2}, {1, 3}, {2, 3}};
        for (int bit = 0; bit < 4; ++bit) {
            const double y = bit * 128 - 192;
            const auto value = c.Gate(K::Or, 112, y, {{decode, lines[bit][0]}, {decode, lines[bit][1]}});
            c.Output(std::format("Q{}", bit), value, 336, y);
        }
        c.Save("rom 4x4");
    }
}

void Lessons(const fs::path& root) {
    {
        Circuit c(root);
        const auto a = c.Part(K::Power, -256, -96, "A"), b = c.Part(K::Power, -256, 96, "B");
        b.Get<Piece>().on = false;
        const auto gate = c.Gate(K::And, 0, 0, {a, b});
        c.Connect(gate, c.Part(K::Lamp, 256, 0, "Light"), 0);
        c.Save("first light", true);
    }
    {
        Circuit c(root);
        const auto a = c.Input("A", -288, -80), b = c.Input("B", -288, 80);
        a.Get<Piece>().on = true;
        for (const auto [kind, name, y] : {std::tuple{K::And, "AND", -144}, {K::Or, "OR", 0}, {K::Xor, "XOR", 144}}) {
            const auto gate = c.Part(kind, 0, y);
            c.Via(a, gate, 0, -208);
            c.Via(b, gate, 1, -112);
            c.Output(name, gate, 256, y);
        }
        c.Save("truth tables", true);
    }
    {
        Circuit c(root);
        const auto chip = c.Chip("half adder", 0, 0);
        for (int i = 0; i < 2; ++i) {
            const auto input = c.Input(i ? "B" : "A", -288, i ? 64 : -64);
            input.Get<Piece>().on = true;
            c.Connect(input, chip, i);
            c.Output(i ? "Carry" : "Sum", {chip, i}, 288, i ? 64 : -64);
        }
        c.Save("add two bits", true);
    }
    {
        Circuit c(root);
        const auto latch = c.Chip("d latch", 0, 0);
        c.Connect(c.Input("D", -256, -64), latch, 0);
        c.Connect(c.Input("E", -256, 64), latch, 1);
        c.Output("Q", latch, 256, -64);
        c.Output("nQ", {latch, 1}, 256, 64);
        c.Save("hold a bit", true);
    }
    {
        Circuit c(root);
        const auto ff = c.Chip("dff", -48, -128), counter = c.Chip("counter 4", -48, 112);
        c.Connect(c.Input("D", -352, -208), ff, 0);
        const auto tick = c.Part(K::Button, -352, -96, "CLK");
        const auto reset = c.Part(K::Button, -352, 96, "CLR");
        c.Via(tick, ff, 1, -268); c.Via(tick, counter, 0, -268);
        c.Via(reset, ff, 2, -208); c.Via(reset, counter, 1, -208);
        c.Output("Q", ff, 192, -144);
        const auto probe = c.Part(K::Probe, 416, 112);
        for (int bit = 0; bit < 4; ++bit) {
            const auto out = c.Part(K::Out, 192, 16 + 64 * bit, std::format("Q{}", bit));
            c.Via({counter, bit}, out, 0, 96 + 32 * std::min(bit, 3 - bit));
            c.Via(out, probe, bit, 284 - 32 * std::min(bit, 3 - bit));
        }
        c.Save("count pulses", true);
    }
    {
        Circuit c(root);
        const auto ram = c.Chip("ram 4x4", 0, 0, 272);
        for (int i = 0; i < 9; ++i) {
            constexpr std::array names{"A0", "A1", "D0", "D1", "D2", "D3", "WE", "CLK", "CLR"};
            const auto control = c.Part(i >= 7 ? K::Button : K::In, i % 2 ? -304 : -432, 48 * i - 192, names[i]);
            if (i == 2 || i == 4) control.Get<Piece>().on = true;
            c.Via(control, ram, i, -184 - 16 * std::min(i, 8 - i));
        }
        for (int i = 0; i < 4; ++i) {
            const auto out = c.Part(K::Out, 336, 80 * i - 120, std::format("Q{}", i));
            c.Via({ram, i}, out, 0, 200 + 40 * std::min(i, 3 - i));
        }
        c.Save("address memory", true);
    }
    {
        Circuit c(root);
        const auto rom = c.Chip("rom 4x4", 0, 0);
        c.Connect(c.Input("A0", -256, -64), rom, 0);
        c.Connect(c.Input("A1", -256, 64), rom, 1);
        for (int i = 0; i < 4; ++i) {
            const auto out = c.Part(K::Out, 288, 80 * i - 120, std::format("Q{}", i));
            c.Via({rom, i}, out, 0, 160 + 40 * std::min(i, 3 - i));
        }
        c.Save("read a rom", true);
    }
    {
        Circuit c(root);
        auto pad = c.Part(K::Keypad, -368, 0);
        pad.Get<Piece>().value = 5;
        const auto encode = c.Chip("encoder 10 to 4", -168, 0, 172);
        const auto decode = c.Chip("bcd to 7 segment", 168, 0, 182);
        const auto digit = c.Part(K::Display, 368, 0);
        for (int i = 0; i < 10; ++i) c.Connect({pad, i}, encode, i);
        for (int i = 0; i < 4; ++i) {
            const auto bit = c.Part(K::Out, 0, -36 + 24 * i, std::format("B{}", i));
            c.Connect({encode, i}, bit, 0);
            c.Connect(bit, decode, i);
        }
        for (int i = 0; i < 7; ++i) c.Connect({decode, i}, digit, i);
        c.Save("keypad to display demo", true);
    }
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    try {
        const fs::path root = fs::absolute(argv[2]);
        if (!fs::create_directories(root)) throw std::runtime_error("Choose a new output folder.");
#ifdef _WIN32
        _wputenv_s(L"PIXIE_USER_DATA", (root / "user-data").c_str());
#endif
        fs::copy(fs::path(argv[1]) / "chips", root / "chips", fs::copy_options::recursive);
        fs::create_directory(root / "circuits");
        Routing(root);
        Arithmetic(root);
        Storage(root);
        Lessons(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
