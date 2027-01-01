#include "Cpu8Rom.hpp"

#include "Chips.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <span>

namespace cpu8 {
namespace {
using E = pixie::Entity;
using K = PieceKind;

// A single address decoder drives a sparse OR matrix. With no active row, the
// instruction outputs read HALT and all control outputs read zero. A second matrix
// decodes the low nibble of the fetched word. Unused control rows remain dark.
struct Matrix {
    pixie::World& w;
    std::vector<E> parts;

    E gate(K kind, double x, double y, std::string label = {}) {
        auto e = CreatePiece(w, kind, {x, y});
        e.Get<Piece>().label = std::move(label);
        parts.push_back(e);
        return e;
    }
    void wire(E from, E to, int pin) {
        parts.push_back(CreateWire(w, from, to, pin, {}));
    }
    E inverse(E input, double x, double y) {
        E inv = gate(K::Not, x, y);
        wire(input, inv, 0);
        return inv;
    }
    std::array<E, 16> decoder(const std::array<E, 8>& bus, int offset, double x, double y) {
        std::array<E, 4> neg;
        std::array<E, 16> select;
        for (int i = 0; i < 4; ++i) neg[i] = inverse(bus[offset+i], x, y + (i-1.5)*128);
        for (int row = 0; row < 16; ++row) {
            auto term = gate(K::And, x+240, y + (row-7.5)*112, std::format("{:X}", row));
            term.Get<Piece>().inputs = 4;
            for (int i = 0; i < 4; ++i) wire((row & (1<<i)) ? bus[offset+i] : neg[i], term, i);
            select[row] = term;
        }
        return select;
    }
    E sum(std::vector<E> terms, double x, double y, bool invert) {
        if (terms.empty()) return gate(invert ? K::Not : K::Buf, x, y);
        while (terms.size() > 1) {
            std::vector<E> next;
            for (std::size_t i = 0; i < terms.size(); i += 4) {
                const int count = static_cast<int>(std::min<std::size_t>(4, terms.size() - i));
                if (count == 1) { next.push_back(terms[i]); continue; }
                const double lane = static_cast<double>(i / 4) - static_cast<double>((terms.size() - 1) / 4) / 2;
                auto join = gate(K::Or, x, y + lane*112);
                join.Get<Piece>().inputs = count;
                for (int pin = 0; pin < count; ++pin) wire(terms[i+pin], join, pin);
                next.push_back(join);
            }
            terms = std::move(next);
            x += 208;
        }
        return invert ? inverse(terms[0], x, y) : terms[0];
    }
};

// The library names a chip by its contents. Distinct source programs must not
// overwrite each other's ROMs when the player saves two separate boards.
std::string RomName(std::string_view text) {
    std::uint64_t id = 14695981039346656037ull;
    for (unsigned char c : text) id = (id ^ c) * 1099511628211ull;
    return std::format("cpu8 rom {:016x}", id);
}

E unique(pixie::World& world, bool rom) {
    E found;
    for (auto [id, chip] : world.Registry().view<const Chip>(entt::exclude<Inside>).each()) {
        if (rom ? !chip.name.starts_with("cpu8 rom ") : chip.name != CoreName) continue;
        if (found) return {};
        found = world.Wrap(id);
    }
    return found;
}
}

E BuildRom(pixie::World& world, const Image& image, std::string_view source, pxPoint at) {
    if (!image) return {};
    Matrix m{world, {}};
    std::array<E, 8> addr{}, arg{};
    for (int i = 0; i < 8; ++i)
        addr[i] = m.gate(K::In, -1480, (i-3.5)*144, std::format("PC{}", i));
    const auto low = m.decoder(addr, 0, -1200, -950);
    const auto high = m.decoder(addr, 4, -1200, 950);
    std::array<std::vector<E>, 12> columns;
    const auto active = std::count_if(image.code.begin(), image.code.end(), [](Word w){return w != Halt;});
    int index = 0;
    for (int pc = 0; pc < 256; ++pc) {
        const Word word = image.code[pc];
        if (word == Halt) continue;
        const double y = (index++ - (static_cast<double>(active)-1) / 2)*112;
        const auto row = m.gate(K::And, -660, y, std::format("{:02X}  {:03X}", pc, word));
        m.wire(low[pc & 15], row, 0);
        m.wire(high[pc >> 4], row, 1);
        for (int bit = 0; bit < 12; ++bit)
            if ((word ^ Halt) & (1 << bit)) columns[bit].push_back(row);
    }
    std::size_t maxTerms = 1;
    for (const auto& column : columns) maxTerms = std::max(maxTerms, column.size());
    const double pitch = 112 * (1 + std::ceil(static_cast<double>(maxTerms) / 4.0));
    for (int bit = 0; bit < 12; ++bit) {
        const auto signal = m.sum(columns[bit], -380, (bit-5.5)*pitch, bit >= 8);
        if (bit < 8) arg[bit] = signal;
        const auto out = m.gate(K::Out, 2350, (bit-11.5)*144, std::format("I{}", bit));
        m.wire(signal, out, 0);
    }
    const auto slot = m.decoder(arg, 0, 840, 860);
    for (int bit = 0; bit < 12; ++bit) {
        std::vector<E> terms;
        for (int id = 1; id < 16; ++id)
            if (image.controls[id] & (1 << bit)) terms.push_back(slot[id]);
        auto signal = m.sum(terms, 1510, (bit-5.5)*560, false);
        const auto out = m.gate(K::Out, 2350, (bit+0.5)*144, std::format("U{}", bit));
        m.wire(signal, out, 0);
    }
    auto result = MakeChip(world, m.parts, RomName(source), at, false);
    result.Get<Chip>().assembly = source;
    result.Get<Piece>().label = "Program ROM";
    ResizeChip(world, result, 316, 648);
    return result;
}

E FindRom(pixie::World& world) { return unique(world, true); }
bool HasBoard(pixie::World& world) { return FindRom(world) && unique(world, false); }

bool Settled(pixie::World& world) {
    if (!ChipsSettled(world)) return false;
    for (auto [id, p] : world.Registry().view<const Piece>(entt::exclude<Inside>).each()) {
        const auto* state = world.Registry().try_get<PieceState>(id);
        if (!state || state->dirty || (p.kind == K::Button && state->level)) return false;
    }
    for (auto [id, wire] : world.Registry().view<const WireState>(entt::exclude<Inside>).each())
        if (!wire.pending.empty()) return false;
    return true;
}

// Automatic and manual steps drive the physical clock. The gates still own every state change.
bool Clock(pixie::World& world, bool automatic) {
    if (!Settled(world)) return automatic;
    E clk;
    for (auto [id, piece] : world.Registry().view<const Piece>(entt::exclude<Inside>).each()) {
        if (piece.kind == K::Button && piece.label == "CLK") clk = world.Wrap(id);
        if (automatic && piece.kind == K::Out && piece.label == "HALT" && OutputOf(world.Wrap(id))) return false;
        if (automatic && piece.kind == K::In && piece.label == "WAIT" && piece.on) return true;
    }
    if (!clk) return false;
    HoldButton(clk, true);
    HoldButton(clk, false);
    return true;
}

void Reset(pixie::World& world) {
    for (auto [id, p] : world.Registry().view<const Piece>(entt::exclude<Inside>).each()) {
        if (p.kind != K::Button || p.label != "CLR") continue;
        E e = world.Wrap(id);
        if (!e.Has<PieceState>()) e.Add<PieceState>();
        HoldButton(e, true);
        HoldButton(e, false);
    }
}

bool ReplaceRom(pixie::World& world, const Image& image, std::string_view source) {
    auto old = FindRom(world);
    if (!image || !old || !unique(world, false) || !old.Get<Chip>().locked) return false;
    const auto ports = PortsOf(world, old);
    if (ports.inputs.size() != 8 || ports.outputs.size() != 24) return false;
    for (int i = 0; i < 8; ++i)
        if (ports.inputs[i].Get<Piece>().label != std::format("PC{}", i)) return false;
    for (int i = 0; i < 24; ++i)
        if (ports.outputs[i].Get<Piece>().label != std::format("{}{}", i < 12 ? "I" : "U", i % 12)) return false;
    const auto transform = old.Get<pixie::Transform2D>();
    auto rom = BuildRom(world, image, source, transform.position);
    if (!rom) return false;
    rom.Get<pixie::Transform2D>() = transform;
    const auto& previous = old.Get<Piece>();
    rom.Get<Piece>().inputPositions = previous.inputPositions;
    rom.Get<Piece>().outputPositions = previous.outputPositions;
    ResizeChip(world, rom, previous.width, previous.height);
    world.Each<Wire>([&](E, Wire& wire) {
        if (wire.from == old.Id()) wire.from = rom.Id();
        if (wire.to == old.Id()) wire.to = rom.Id();
    });
    DestroyChip(world, old);
    MarkWiresChanged(world);
    PlaceContents(world, nullptr);
    RouteAllWires(world, false, true);
    Reset(world);
    return true;
}
} // namespace cpu8
