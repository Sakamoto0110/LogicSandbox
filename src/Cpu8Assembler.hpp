#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cpu8 {
// The ROM has one 12-bit word at each eight-bit address. The second store holds
// controls for the fifteen nonzero slots of opcode zero. It never runs C++ code.
using Word = std::uint16_t;
constexpr Word Halt = 0xf00;
constexpr int VectorBase = 252;
constexpr std::size_t MaxSource = 16384, MaxLines = 512;
struct Line {
    int address = -1;
    Word word = 0;
    bool control = false;
};
struct Image {
    std::array<Word, 256> code{};
    std::array<Word, 16> controls{};
    std::array<std::string, 16> names{};
    std::vector<Line> listing;
    std::string error;
    int errorLine = -1;
    explicit operator bool() const { return error.empty(); }
};

Image Assemble(std::string_view source);
std::string Disassemble(Word word, const Image& image);
std::string Bits(Word word);

inline constexpr std::string_view FirstProgram =
    "LDI 200\n"
    "ADDI 42\n"
    "OUT\n"
    "HALT";
inline constexpr std::string_view InterruptProgram =
    ".op TICK 1 ADD 1 OUT\n"
    ".vector 0 service\n"
    ".vector 1 service\n"
    ".vector 2 service\n"
    ".vector 3 service\n"
    "\n"
    "LDI 200\n"
    "ADDI 42\n"
    "ST 0\n"
    "LD 0\n"
    "TICK\n"
    "HALT\n"
    "\n"
    ".org 32\n"
    "service:\n"
    "LDI 99\n"
    "ST 1\n"
    "OUT\n"
    "IRET";
inline constexpr std::string_view CustomProgram =
    ".op LIGHT 2 OR 128 OUT\n"
    ".op TURN 3 ROL OUT\n"
    "LDI 1\n"
    "LIGHT\n"
    "TURN\n"
    "HALT";
} // namespace cpu8
