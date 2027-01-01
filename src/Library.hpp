#pragma once

#include "Saves.hpp"

#include "pixie/runtime/Entity.hpp"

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

// The player's active saved circuits, in saves-v2/ in the game's folder of player files. The library
// keeps one circuit's own level per file, each chip in it written as an empty box naming its circuit
// (a reference), resolved in the library when it is loaded. New saves use these shelves:
//
//   saves/chips/<name>.json      reusable logic, with or without nested chips;
//   saves/devices/<name>.json    a part with interface pieces at its top (a pinpad, a keypad, a
//                                button, a display, a probe): a device, placed with its face;
//   saves/circuits/<name>.json   a whole circuit, as saved with nothing selected (the demos);
//   saves/bundles/<name>.json    one file holding a circuit and every circuit it uses, once each,
//                                which loads without the library.
//
// Legacy saves/templates/ and parts in saves/circuits/ remain readable. Listing never moves them.
// Saving an explicitly selected name shelves it afresh (a same-named copy on another shelf goes).
//
// A circuit file is a set of entities as the engine writes them (WriteEntities), with the meta
// {"kind": "circuit", "name", "whole", "device", "pieces", "wires", "inputs", "outputs", "uses"};
// a bundle is {"format": "logic-circuit-bundle", "version": 1, "root": <name>, "meta": <root meta>,
// "circuits": {<name>: <circuit>}}. The added device/root metadata is optional in legacy files.
// Saving writes both: the circuit, every circuit under it down to the gates, and its bundle.

// saves-v2/ in the game's folder of player files; empty when that folder cannot be made.
std::filesystem::path SavesFolder(std::string_view projectName);

// Creates a previously absent save root with only half/full adder library files. An existing root,
// even if empty, is left alone; edited or deliberately removed starter chips never reappear.
SaveReport InitializeStarterLibrary(const std::filesystem::path& saves);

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

// One self-contained chip package. Complete definitions are normalized and shared inside this file;
// writing it never changes dependency files in the user's library.
SaveReport SaveChipDocument(pixie::World& world, const pixie::ComponentTypes& types, pixie::Entity chip,
                           std::string_view name, const std::filesystem::path& file, bool overwrite);

// A saved circuit the Load menu offers: from the library, or a bundle; `whole` when it was a whole
// circuit (loading it replaces the one on screen) rather than a part (added, as a paste).
struct SaveInfo {
    std::filesystem::path path;
    std::string name;
    // Its folder in saves/: its shelf in the library (templates, chips, devices, circuits), or bundles.
    std::string shelf;
    bool bundle = false;
    bool whole = false;
    int pieces = 0;
    int wires = 0;
    // Content classification and port counts come from metadata, independently of its folder.
    bool device = false;
    int inputs = 0;
    int outputs = 0;
    bool chipDocument = false;
};

// The file of the circuit `name` in `saves`' library, on whichever shelf it is; empty when it is on
// none.
std::filesystem::path LibraryFile(const std::filesystem::path& saves, std::string_view name);

// The circuits in `saves`' library, then its bundles, each by name. Read-only, including legacy
// classification; package metadata comes from that package rather than a library namesake.
std::vector<SaveInfo> ListSaves(const std::filesystem::path& saves);

// The circuit last loaded or saved, recorded for tools that explicitly request a reopen.
void RememberLast(const std::filesystem::path& saves, std::string_view name);
std::optional<std::string> LastSaved(const std::filesystem::path& saves);

// Loads `save`: a whole circuit replaces every piece and wire; a part is added with its middle at
// `at` (snapped to the grid). Its chips are filled from the library (or, for a bundle, from the
// bundle), down to the gates; a circuit that names one that cannot be found, or names itself, loads
// nothing. `added` gets what was added at the top. The loaded pieces still need their looks, routes,
// and dark wires, as the project prepares a circuit. Not during a step.
SaveReport LoadFromLibrary(pixie::World& world, const pixie::ComponentTypes& types, const SaveInfo& save, pxPoint at,
                           std::vector<pixie::Entity>& added);

// Loads a portable bundle directly from its JSON bytes into an unpublished World.
SaveReport LoadCircuitBundle(pixie::World& world, const pixie::ComponentTypes& types, std::string_view text);

// Removes every piece and wire: a new, empty circuit.
void ClearCircuit(pixie::World& world);
