#pragma once

#include "Cpu8Assembler.hpp"
#include "pixie/runtime/Entity.hpp"
#include <pixie/pxPoint.hpp>

namespace pixie { class World; }
namespace cpu8 {
inline constexpr std::string_view Example = "8-bit cpu";
inline constexpr std::string_view CoreName = "pipeline cpu 8";
pixie::Entity BuildRom(pixie::World& world, const Image& image, std::string_view source, pxPoint at);
pixie::Entity FindRom(pixie::World& world);
bool HasBoard(pixie::World& world);
bool Settled(pixie::World& world);
bool Clock(pixie::World& world, bool automatic);
bool ReplaceRom(pixie::World& world, const Image& image, std::string_view source);
void Reset(pixie::World& world);
} // namespace cpu8
