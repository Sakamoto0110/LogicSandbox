#pragma once
#include "pixie/runtime/Entity.hpp"
namespace pixie { class World; class Camera2D; }

// Moves real components and reroutes their existing wires; electrical endpoints and state stay intact.
bool LayoutCalculatorBoard(pixie::World& world, pixie::Entity chip);
bool IsBoardControl(pixie::Entity piece);
void RevealCircuitBoard(pixie::World& world, pixie::Entity chip, bool revealed);
bool FrameCircuitBoard(pixie::World& world, pixie::Camera2D& camera, pixie::Entity chip, bool overview = false);
pixie::Entity TopCircuitBoard(pixie::World& world);

// Reroutes a direct physical level around component bodies; endpoint identities are retained.
void RoutePhysicalLevel(pixie::World& world, pixie::Entity chip);
bool FrameCircuitOverview(pixie::World& world, pixie::Camera2D& camera);
