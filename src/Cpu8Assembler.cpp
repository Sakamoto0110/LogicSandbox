#include "Cpu8Assembler.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <sstream>

namespace cpu8 {
namespace {
constexpr std::array<std::string_view, 16> Ops{"NOP", "LDI", "ADDI", "SUBI", "ANDI", "XORI", "LD", "ST",
                                                "JMP", "JZ", "JNZ", "CALL", "RET", "OUT", "IRET", "HALT"};
constexpr std::array<std::string_view, 8> Functions{"", "SET", "ADD", "SUB", "AND", "XOR", "OR", "ROL"};
using Tokens = std::vector<std::string>;
bool Identifier(std::string_view name) {
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    return !name.empty() && name.size() <= 20 && letters.find(name.front()) != letters.npos &&
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789") == name.npos;
}
int Number(std::string_view token) {
    int base = 10;
    if (token.starts_with("0X") || token.starts_with("0B")) {
        base = token[1] == 'X' ? 16 : 2;
        token.remove_prefix(2);
    }
    if (token.empty() || token.front() == '-') return -1;
    int value = 0;
    const auto end = token.data() + token.size();
    const auto parsed = std::from_chars(token.data(), end, value, base);
    return parsed.ec == std::errc{} && parsed.ptr == end ? value : -1;
}
template<class T> int Lookup(const T& names, std::string_view name) {
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}
Tokens Tokenize(std::string_view text) {
    std::string line(text.substr(0, text.find_first_of(";#")));
    for (char& ch : line) if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
    std::istringstream input(line);
    Tokens result;
    for (std::string token; input >> token;) result.push_back(token);
    return result;
}
}

Image Assemble(std::string_view source) {
    Image result;
    result.code.fill(Halt);
    std::array<bool, 256> used{};
    std::map<std::string, int> labels;
    std::vector<Tokens> lines;
    auto fail = [&](std::size_t line, std::string message) {
        result.errorLine = static_cast<int>(line);
        result.error = std::move(message);
        return result;
    };
    if (source.size() > MaxSource) return fail(0, "Source exceeds 16 KiB.");
    int pc = 0;
    // First pass assigns addresses, including out-of-line vectors, and builds the control ROM.
    for (;;) {
        const auto end = source.find('\n');
        const auto index = lines.size();
        if (index >= MaxLines) return fail(index, "Use at most 512 lines.");
        auto& tokens = lines.emplace_back(Tokenize(source.substr(0, end)));
        auto& row = result.listing.emplace_back();
        if (!tokens.empty() && tokens.front().ends_with(':')) {
            const std::string label = tokens.front().substr(0, tokens.front().size() - 1);
            if (!Identifier(label) || pc > 255) return fail(index, "Invalid label or address.");
            if (!labels.emplace(label, pc).second) return fail(index, "Label already defined.");
            tokens.erase(tokens.begin());
        }
        if (!tokens.empty()) {
            const auto& op = tokens[0];
            if (op == ".ORG") {
                if (tokens.size() != 2 || (pc = Number(tokens[1])) < 0 || pc > 255)
                    return fail(index, "Use .org followed by an address from 0 to 255.");
            } else if (op == ".OP") {
                if (tokens.size() < 4 || !Identifier(tokens[1]) || Lookup(Ops, tokens[1]) >= 0 ||
                    Lookup(result.names, tokens[1]) >= 0)
                    return fail(index, "Choose a new name. Example: .op TICK 1 ADD 1 OUT");
                const int slot = Number(tokens[2]), mode = Lookup(Functions, tokens[3]);
                if (slot < 1 || slot > 15 || result.controls[slot])
                    return fail(index, "Choose an unused slot from 1 to 15.");
                if (mode < 1) return fail(index, "Use SET, ADD, SUB, AND, XOR, OR or ROL.");
                const std::size_t count = mode == 7 ? 4 : 5;
                const bool emit = tokens.size() == count + 1 && tokens.back() == "OUT";
                if (!emit && tokens.size() != count)
                    return fail(index, mode == 7 ? "Use ROL or ROL OUT." : "Give a byte, then optionally OUT.");
                const int arg = mode == 7 ? 0 : Number(tokens[4]);
                if (arg < 0 || arg > 255) return fail(index, "The control constant must fit in one byte.");
                row = {slot, static_cast<Word>((emit ? 0x800 : 0) | (mode << 8) | arg), true};
                result.names[slot] = tokens[1];
                result.controls[slot] = row.word;
            } else {
                if (op == ".VECTOR") {
                    const int id = tokens.size() == 3 ? Number(tokens[1]) : -1;
                    if (id < 0 || id > 3) return fail(index, "Use .vector 0..3 handler.");
                    row.address = VectorBase + id;
                } else {
                    if (pc > 255) return fail(index, "The program crossed the end of ROM.");
                    row.address = pc++;
                }
                if (used[row.address]) return fail(index, std::format("ROM address 0x{:02X} already used.", row.address));
                used[row.address] = true;
            }
        }
        if (end == source.npos) break;
        source.remove_prefix(end + 1);
    }
    // Second pass resolves forward labels. Gaps retain HALT, including unused vectors.
    for (std::size_t i = 0; i < lines.size(); ++i) {
        auto& row = result.listing[i];
        if (row.address < 0 || row.control) continue;
        const auto& tokens = lines[i];
        const auto& name = tokens[0];
        const bool vector = name == ".VECTOR";
        const int custom = Lookup(result.names, name);
        if (name == ".WORD") {
            const int raw = tokens.size() == 2 ? Number(tokens[1]) : -1;
            if (raw < 0 || raw > 4095) return fail(i, "Use a 12-bit word from 0 to 0xFFF.");
            row.word = static_cast<Word>(raw);
        } else if (custom > 0) {
            if (tokens.size() != 1) return fail(i, "This instruction takes its constant from the control ROM.");
            row.word = static_cast<Word>(custom);
        } else {
            const int op = vector ? 8 : Lookup(Ops, name);
            if (op < 0) return fail(i, "Unknown instruction. Use .op to define a new one.");
            const bool takesArg = op >= 1 && op <= 11;
            if (tokens.size() != (vector ? 3u : takesArg ? 2u : 1u))
                return fail(i, takesArg ? "Expected one operand." : "This instruction takes no operand.");
            int arg = 0;
            if (takesArg) {
                const auto& operand = tokens.back();
                arg = Number(operand);
                if (op >= 8 && labels.contains(operand)) arg = labels.at(operand);
                if (arg < 0 || arg > 255) return fail(i, op >= 8 ? "Unknown label or address." : "Use a byte from 0 to 255.");
                if ((op == 6 || op == 7) && arg > 15) return fail(i, "RAM has 16 addresses, 0 to 15.");
            }
            row.word = static_cast<Word>((op << 8) | arg);
        }
        result.code[row.address] = row.word;
    }
    return result;
}

std::string Disassemble(Word word, const Image& image) {
    const int op = (word >> 8) & 15, arg = word & 255;
    if (op == 0 && arg > 0 && arg < 16 && !image.names[arg].empty()) return image.names[arg];
    if (!op || op >= 12) return std::string(Ops[op]);
    return op >= 8 ? std::format("{} 0x{:02X}", Ops[op], arg) : std::format("{} {}", Ops[op], arg);
}

std::string Bits(Word word) {
    return std::format("{:04b} {:08b}", (word >> 8) & 15, word & 255);
}
} // namespace cpu8
