#pragma once

#include "pixie/runtime/Entity.hpp"

#include <pixie/math/pxVec.hpp>
#include <pixie/pxPoint.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pixie {
class ComponentTypes;
class World;
}

// The player's circuit, saved with Ctrl + S and loaded with Ctrl + O: every piece and wire, written as
// a set of entities (WriteEntities) with the meta {"kind": "circuit", "pieces": N, "wires": M}. It is
// the form templates take too, with another kind. What signals are doing is not saved.

// What a save or a load did, and what to tell the player.
struct SaveReport {
    bool ok = false;
    std::string message;
};

// circuit.json in the game's folder of player files (UserDataFolder); empty when that folder cannot
// be made.
std::filesystem::path CircuitPath(std::string_view projectName);

// Writes the World's pieces and wires to `path`, replacing what was there; a failed write keeps the
// old file.
SaveReport SaveCircuit(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& path);

// Replaces the World's pieces and wires with those saved at `path`, keeping their scene IDs. Nothing
// changes when there is no file, or when it is not a circuit this game reads. The loaded circuit
// still needs its looks, routes, and dark wires (the project's PrepareCircuit). Not during a step.
SaveReport LoadCircuit(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& path);

// A copy of some pieces and the wires between them, in the same form, with the meta
// {"kind": "copy", ...}; wires with an end outside `pieces` are left out.
struct Copy {
    std::string text;
    int pieces = 0;
    int wires = 0;
};
Copy CopyPieces(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces);

// Adds a copy's pieces and wires to the World under new scene IDs, its wires between the new pieces,
// moved so that the pieces' middle lands on `at` (snapped to the grid), or else by `offset`; each
// piece gets its look and each wire its route, dark. Returns what it added; nothing when the copy
// cannot be read. Not during a step.
std::vector<pixie::Entity> PasteCopy(pixie::World& world, const pixie::ComponentTypes& types, std::string_view text,
                                     std::optional<pxPoint> at, pxVec2 offset);
