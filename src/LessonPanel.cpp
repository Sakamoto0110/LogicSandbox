#include "LessonPanel.hpp"
#include "Chips.hpp"
#include "ProcessorHints.hpp"
#include "Signals.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/World.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <map>

namespace {
// Inputs, outputs and lamps are the measurement points. Read the arrived signal, so that Step
// can show the time between a switch changing and a gate or a memory output responding.
struct Measurements {
    std::map<std::string_view, int> values;
    std::vector<std::string_view> outputNames;
    explicit Measurements(pixie::World& world) {
        for (const auto [id, piece] : world.Registry().view<const Piece>(entt::exclude<Inside>).each()) {
            if (piece.label.empty() || !(IsInputPort(piece.kind) || IsOutputPort(piece.kind) || piece.kind == PieceKind::Button))
                continue;
            const auto [item, unique] = values.emplace(piece.label, OutputOf(world.Wrap(id)) ? 1 : 0);
            if (!unique) item->second = -1;
            if (IsOutputPort(piece.kind)) outputNames.push_back(piece.label);
        }
    }
    int Bit(std::string_view name) const {
        const auto it = values.find(name);
        return it == values.end() ? -1 : it->second;
    }
    std::string Signal(std::string_view name) const {
        const auto value = Bit(name);
        return value < 0 ? "–" : std::to_string(value);
    }
    std::string Bits(std::string_view prefix, int width) const {
        std::string result;
        for (int i = width - 1; i >= 0; --i) result += Signal(std::format("{}{}", prefix, i));
        return result;
    }
    int Nibble(std::string_view prefix, int offset = 0) const {
        int out = 0;
        for (int i = 0; i < 4; ++i) {
            const int bit = Bit(std::format("{}{}", prefix, offset + i));
            if (bit < 0) return -1;
            out |= bit << i;
        }
        return out;
    }
    std::string Decimal(std::string_view prefix, int width) const {
        std::uint64_t word = 0;
        for (int i = 0; i < width; ++i) {
            const int value = Bit(std::format("{}{}", prefix, i));
            if (value < 0) return "–";
            word |= static_cast<std::uint64_t>(value) << i;
        }
        return std::to_string(word);
    }
};

constexpr std::array mnemonics{"NOP", "LDI", "ADDI", "SUBI", "ANDI", "XORI", "LD", "ST",
                               "JMP", "JZ", "JNZ", "CALL", "RET", "PUT", "REG", "HALT"};

// This text only interprets the output pins. The stored circuit performs all execution.
std::string Instruction(int op, int arg) {
    if (op < 0 || arg < 0) return "–";
    const auto name = mnemonics[op];
    if (op == 0 || op == 12 || op == 15) return name;
    if (op == 6 || op == 7) return std::format("{} [{}]", name, arg & 3);
    if (op == 9 || op == 10) return std::format("{} {:+}", name, arg >= 8 ? arg - 16 : arg);
    if (op == 13) return std::format("PUT R{}", arg >> 2);
    if (op == 14) {
        constexpr std::array functions{"ADD", "SUB", "AND", "XOR"};
        return std::format("{} R{}", functions[arg & 3], arg >> 2);
    }
    return std::format("{} {}", name, arg);
}

void ProcessorReadout(const Measurements& s, bool cpu, LessonReadout& result) {
    auto& rows = result.rows;
    rows.emplace_back("PC", s.Decimal("PC", 4));
    if (cpu) {
        const int op = s.Nibble("OP"), arg = s.Nibble("ARG");
        rows.emplace_back("Byte", op < 0 || arg < 0 ? "–" : std::format("0x{:X}{:X}", op, arg));
        rows.emplace_back("Next", Instruction(op, arg));
        rows.emplace_back("A", s.Bits("A", 4) + "   " + s.Decimal("A", 4));
        rows.emplace_back("Redirect", s.Signal("TAKE"));
        rows.emplace_back("Halt", s.Signal("HALT"));
        if (s.Bit("EXT") == 1) result.tip = "EXT selects D7-D0.\nSet the byte and wait.\nCLK runs it once.";
        else if (s.Bit("HALT") == 1) result.tip = "Halted. Read A.\nCLR restarts the ROM.\nEXT uses D7-D0.";
        else if (op == 9 || op == 10) result.tip = "Branch from PC + 1.\nRedirect = 1 takes it.\nWatch A reach zero.";
        else result.tip = "CLK runs Next. Wait\nfor the new byte.\nCLR restarts the ROM.";
    } else {
        const auto stage = [&](std::string_view key, std::string_view valid) -> std::string {
            const int op = s.Nibble(key);
            if (s.Bit(valid) == 0) return "empty";
            return op < 0 || s.Bit(valid) < 0 ? "–" : mnemonics[op];
        };
        rows.emplace_back("Decode", stage("ID", "IV"));
        rows.emplace_back("Execute", stage("EX", "EV"));
        rows.emplace_back("Wait", s.Signal("WAIT"));
        rows.emplace_back("Hazard", s.Signal("HAZ"));
        rows.emplace_back("Redirect", s.Signal("REDIR"));
        result.tip = "WAIT holds both.\nHAZ empties execute.\nREDIR loads TGT.";
    }
}

void PracticeReadout(const Measurements& s, const CatalogEntry& part, LessonReadout& result) {
    const auto name = part.circuit;
    auto& rows = result.rows;
    if (part.ProcessorLab()) {
        ProcessorReadout(s, name == "teaching cpu", result);
        return;
    }
    const auto experiment = ProcessorHint(name);
    if (!experiment.empty()) {
        result.tip = experiment;
        const bool fetched = name == "instruction memory" || name == "instruction register" ||
            name == "instruction fetch unit" || name == "instruction field extractor" ||
            name == "instruction decoder" || name == "operand decoder";
        const bool buffered = name == "instruction buffer" || name == "instruction queue" ||
            name == "pipeline register";
        if (fetched || buffered) {
            const std::string_view key = fetched ? "I" : "Q";
            const bool present = !buffered || (name == "instruction buffer" ? s.Bit("VALID") == 1
                : name == "pipeline register" ? s.Bit("V") == 1 : s.Bit("EMPTY") == 0);
            rows.emplace_back("Word", present ? Instruction(s.Nibble(key, 4), s.Nibble(key)) : "empty");
        }
        if (name == "instruction decoder") {
            rows.emplace_back("Opcode", s.Bits("OP", 4));
            rows.emplace_back("Operand", s.Bits("ARG", 4));
            rows.emplace_back("ALU", s.Bits("ALU", 2));
            rows.emplace_back("Write A", s.Signal("WA"));
            rows.emplace_back("Store", s.Signal("STORE"));
            return;
        }
    }
    if (name == "fpu") {
        constexpr std::array values{"0", "0.5", "1", "1.5", "2", "3", "4", "6"};
        for (const std::string_view key : {"A", "B", "Y"}) {
            const auto bits = s.Bits(key, 4);
            if (bits.find_first_not_of("01") != std::string::npos) {
                rows.emplace_back(key, "–");
                continue;
            }
            const int magnitude = 4 * (bits[1] - '0') + 2 * (bits[2] - '0') + bits[3] - '0';
            rows.emplace_back(key, std::format("{}   {}{}", bits, bits[0] == '1' && magnitude ? "-" : "", values[magnitude]));
        }
        rows.emplace_back("MUL", s.Signal("MUL"));
        rows.emplace_back("Overflow", s.Signal("OV"));
        result.tip = "Try 1.5 × 2 = 3.\nMUL off adds instead.\nValues stop at ±6.";
        return;
    }
    // Group consecutive pin names such as Q0..Q3. Single pins such as DIV0 keep their names.
    std::map<std::string, int> groups;
    for (const auto& [label, _] : s.values) {
        const auto split = label.find_last_not_of("0123456789") + 1;
        std::string key(label.substr(0, split));
        if (!key.empty() && split < label.size() && s.values.contains(key + "0") && s.values.contains(key + "1")) {
            int width = 0;
            while (width < 64 && s.values.contains(key + std::to_string(width))) ++width;
            groups[key] = width;
        } else groups[std::string(label)] = 0;
    }
    const auto isOutput = [&](const std::string& key, int width) {
        const auto pin = width ? key + "0" : key;
        return std::find(s.outputNames.begin(), s.outputNames.end(), pin) != s.outputNames.end();
    };
    for (const bool output : {true, false}) {
        for (const auto& [key, width] : groups) {
            if (rows.size() == 6 || isOutput(key, width) != output) continue;
            std::string text = width ? s.Decimal(key, width) : s.Signal(key);
            if (width && width <= 6) text = s.Bits(key, width) + "   " + text;
            rows.emplace_back(key, text);
        }
    }
    if (!experiment.empty()) return;
    if (part.primitive) result.tip = "Toggle each input.\nPredict Y before you\nchange the next bit.";
    else if (name == "alu") result.tip = "OP1 OP0 select\n00 add     01 subtract\n10 AND    11 XOR";
    else if (name == "tri-state buffer") result.tip = "EN off means Z = 1.\nRead Y only when\nDRIVE is high.";
    else if (name == "sram") result.tip = "Set A and D. Pulse WE.\nLower WE before\nchanging address.";
    else if (s.values.contains("CLK")) result.tip = "Set inputs, then wait.\nPulse CLK to commit.\nCLR resets the state.";
    else result.tip = "Change the input bits.\nDouble-click the chip\nto see its wiring.";
}
}

LessonReadout ReadLesson(pixie::World& world, const CatalogEntry& lesson) {
    LessonReadout result;
    auto& rows = result.rows;
    auto& tip = result.tip;
    const auto name = lesson.circuit;
    if (lesson.Bundle()) {
        rows = {{"Reset", "AC"}, {"Enter A", "12   OK"}, {"Enter B", "3   OK"}, {"Add", "15"}, {"Subtract", "9"}};
        tip = "Press compute after\nboth operands. Toggle\nSUB and compute again.";
        return result;
    }
    const Measurements s(world);
    const auto signal = [&](std::string_view key) { rows.emplace_back(key, s.Signal(key)); };
    if (lesson.practice) {
        PracticeReadout(s, lesson, result);
    } else if (name == "first light" || name == "truth tables" || name == "add two bits") {
        signal("A"); signal("B");
        if (name == "first light") {
            signal("Light");
            tip = "Try both switches.\nOnly 1 AND 1 gives 1.\nStep to see the delay.";
        } else if (name == "truth tables") {
            signal("AND"); signal("OR"); signal("XOR");
            tip = "With both inputs high,\nOR stays high and\nXOR goes low.";
        } else {
            signal("Carry"); signal("Sum");
            rows.emplace_back("Binary", s.Signal("Carry") + s.Signal("Sum"));
            tip = "Read the carry first.\nBinary 10 means two.\nOpen the chip to see why.";
        }
    } else if (name == "hold a bit") {
        signal("D"); signal("E"); signal("Q"); signal("nQ");
        tip = "E = 1 lets data through.\nE = 0 holds Q, even if\nD changes.";
    } else if (name == "count pulses") {
        signal("D"); signal("Q");
        rows.emplace_back("Q3–Q0", s.Bits("Q", 4));
        rows.emplace_back("Count", s.Decimal("Q", 4));
        tip = "Each rising edge adds\none. After 15 the next\npulse returns to zero.";
    } else if (name == "address memory" || name == "read a rom") {
        rows.emplace_back("Address", s.Decimal("A", 2));
        rows.emplace_back("A1 A0", s.Bits("A", 2));
        if (name == "address memory") {
            rows.emplace_back("D3–D0", s.Bits("D", 4));
            signal("WE");
            tip = "Write on rising CLK.\nSwitch WE off to read.\nCLR clears all words.";
        } else tip = "Addresses 0, 1, 2, 3\nstore 3, 5, 10, 12.\nInspect the OR gates.";
        rows.emplace_back("Q3–Q0", s.Bits("Q", 4));
        rows.emplace_back("Value", s.Decimal("Q", 4));
    } else if (name == "adder 8 demo") {
        rows.emplace_back("A", s.Decimal("A", 8)); rows.emplace_back("B", s.Decimal("B", 8));
        signal("Cin");
        rows.emplace_back("Sum", s.Decimal("S", 8)); signal("Cout");
        tip = "Cout adds 256 to the\nlow byte. Try turning\nall inputs on.";
    } else if (name == "bus demo") {
        rows.emplace_back("I7–I0", s.Bits("I", 8));
        rows.emplace_back("Byte", s.Decimal("I", 8));
        tip = "One bus carries eight\nbits. Compare the two\noutput banks.";
    } else if (name == "keypad to display demo") {
        rows.emplace_back("B3–B0", s.Bits("B", 4));
        rows.emplace_back("Digit", s.Decimal("B", 4));
        tip = "The encoder makes a\nbinary digit. The decoder\nlights seven segments.";
    }
    return result;
}

pxRect LessonBounds(pxVec2 view) {
    if (view.x < 620 || view.y < 484) return {0, 0, 0, 0};
    return {view.x - 174, 208, 162, 218};
}

void DrawLesson(pixie::World& world, pixie::ScreenCanvas& screen, const CatalogEntry& lesson) {
    const auto box = LessonBounds(screen.Size());
    if (box.width == 0) return;
    const auto stats = ReadLesson(world, lesson);
    constexpr auto font = "assets/inter-regular.ttf";
    const pixie::TextStyle label{font, 12, {176, 192, 208}}, value{font, 13, {253, 211, 113}},
        title{font, 11, {105, 221, 196}}, help{font, 11, {160, 181, 200}};
    const double x = box.x + 11, right = box.x + box.width - 11;
    screen.Rect({box.x, box.y}, {box.width, box.height}, {18, 27, 40, 250});
    screen.Rect({box.x, box.y}, {box.width, 2}, {64, 151, 141});
    screen.Text(lesson.Bundle() ? "TRY IT" : "LIVE SIGNALS", {x, box.y + 11}, title);
    screen.Text("[H]", {right - 17, box.y + 11}, help);
    double y = box.y + 36;
    for (const auto& [key, reading] : stats.rows) {
        screen.Text(key, {x, y}, label);
        screen.Text(reading, {right - screen.MeasureText(reading, value).x, y - 1}, value);
        y += 20;
    }
    screen.Rect({x, box.y + 160}, {right - x, 1}, {46, 63, 80});
    screen.Text(stats.tip, {x, box.y + 168}, help);
}
