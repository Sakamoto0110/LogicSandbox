#pragma once

#include "Saves.hpp"

#include "pixie/runtime/Entity.hpp"

#include <pixie/pxPoint.hpp>

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pixie {
class ComponentTypes;
class World;
}

// The player's saved circuits, on disk, in saves/ in the game's folder of player files:
//
//   saves/circuits/<name>.json   the library: one circuit's own level per file, each chip in it
//                                written as an empty box naming its circuit (a reference), resolved
//                                in the library when it is loaded;
//   saves/bundles/<name>.json    one file holding a circuit and every circuit it uses, once each,
//                                which loads without the library.
//
// A circuit file is a set of entities as the engine writes them (WriteEntities), with the meta
// {"kind": "circuit", "name", "whole", "pieces", "wires", "inputs", "outputs", "uses"}; a bundle is
// {"format": "logic-circuit-bundle", "version": 1, "root": <name>, "circuits": {<name>: <circuit>}}.
// Saving writes both: the circuit, every circuit under it down to the gates, and its bundle.

// saves/ in the game's folder of player files; empty when that folder cannot be made.
std::filesystem::path SavesFolder(std::string_view projectName);

// Why `pieces` cannot be saved as a circuit (or a template, as `what` says), as the game says it;
// empty when they can. Nothing selected means the whole circuit. A lone piece the hotbar already
// gives (a gate, a port, a source, a lamp, a relay, a clock) is never saved: it is no circuit.
std::string WhyNotSaved(pixie::World& world, std::span<const pixie::Entity> pieces, std::string_view what);

// Saves `pieces` (the selection; none: the whole circuit) as the circuit `name`, with every circuit
// inside its chips, at any depth, into `saves`' library, and the whole as one bundle. A lone chip
// selected is saved as its own content under `name`. Two chips of the same circuit that differ are
// refused, as is anything WhyNotSaved refuses.
SaveReport SaveToLibrary(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces,
                         std::string_view name, const std::filesystem::path& saves);

// A saved circuit the Load menu offers: from the library, or a bundle; `whole` when it was a whole
// circuit (loading it replaces the one on screen) rather than a part (added, as a paste).
struct SaveInfo {
    std::filesystem::path path;
    std::string name;
    bool bundle = false;
    bool whole = false;
    int pieces = 0;
    int wires = 0;
};

// The circuits in `saves`' library, then its bundles, each by name.
std::vector<SaveInfo> ListSaves(const std::filesystem::path& saves);

// Loads `save`: a whole circuit replaces every piece and wire; a part is added with its middle at
// `at` (snapped to the grid). Its chips are filled from the library (or, for a bundle, from the
// bundle), down to the gates; a circuit that names one that cannot be found, or names itself, loads
// nothing. `added` gets what was added at the top. The loaded pieces still need their looks, routes,
// and dark wires, as the project prepares a circuit. Not during a step.
SaveReport LoadFromLibrary(pixie::World& world, const pixie::ComponentTypes& types, const SaveInfo& save, pxPoint at,
                           std::vector<pixie::Entity>& added);

// Removes every piece and wire: a new, empty circuit.
void ClearCircuit(pixie::World& world);
