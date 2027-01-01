#pragma once

#include <pixie/pxPoint.hpp>

namespace pixie {
class ComponentTypes;
class World;
}

inline constexpr double kCircuitGrid = 16.0;

pxPoint SnapToCircuitGrid(pxPoint point);
void DescribeCircuitComponents(pixie::ComponentTypes& types);
void PrepareCircuitWorld(pixie::World& world);
