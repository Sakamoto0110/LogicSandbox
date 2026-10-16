#pragma once

#include <pixie/pxPoint.hpp>
#include <pixie/pxRect.hpp>

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// What gates.json measures of one sprite, in its own units (0 to 1, Y down): the points where input
// pins meet the body, by side and count; where the output starts; and the body's box. gates.json is
// copied from the shared resources into assets/ and built into the game (see CMakeLists.txt), so the
// game never reads it at run time.
struct GateShape {
    // Sides as gates.json numbers them.
    static constexpr int kTop = 0;
    static constexpr int kLeft = 1;
    static constexpr int kBottom = 2;
    static constexpr int kRight = 3;

    // inputs[side][n - 1]: the n anchors of n inputs on that side; empty for a side without inputs.
    std::array<std::vector<std::vector<pxPoint>>, 4> inputs;
    std::optional<int> outputSide;
    std::optional<pxPoint> output;
    pxRect body;

    // The anchors for `count` inputs on `side`; empty when the side does not take that many.
    std::span<const pxPoint> Inputs(int side, int count) const;
};

// The shape of the sprite named `name` in gates.json ("and", "power-on"); null for an unknown name.
const GateShape* FindGateShape(std::string_view name);

// The unit vector pointing out of the body on `side`, in the sprite's units.
pxPoint SideNormal(int side);
