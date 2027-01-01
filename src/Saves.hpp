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
// piece gets its look and each wire its route, dark; chips keep their content. Returns what it added
// at the top (not the chips' content); nothing when the copy cannot be read. Not during a step.
std::vector<pixie::Entity> PasteCopy(pixie::World& world, const pixie::ComponentTypes& types, std::string_view text,
                                     std::optional<pxPoint> at, pxVec2 offset);

// A part of a circuit saved under a name, to be placed again as a chip: some pieces, the wires between
// them, and everything inside the chips among them, in the same form, with the meta {"kind":
// "template", "name", "inputs", "outputs", "pieces", "wires"}. Its inputs are its power sources and
// In ports, its outputs its lamps and Out ports: the chip's pins.
struct TemplateInfo {
    std::filesystem::path path;
    std::string name;
    int inputs = 0;
    int outputs = 0;
    int pieces = 0;
    int wires = 0;
};

// How many inputs and outputs `pieces` have as a template: their input and output ports.
struct PinCounts {
    int inputs = 0;
    int outputs = 0;
};
PinCounts CountPins(pixie::World& world, std::span<const pixie::Entity> pieces);

// The authoring templates' folder, templates-v2/ in the game's folder of player files; empty when it
// cannot be made.
std::filesystem::path TemplatesFolder(std::string_view projectName);

// Why `pieces` cannot be a template, as the game says it; empty when they can. A lone piece the
// hotbar already gives (a gate, a port, a source, a lamp, a relay, a clock) is no template: a template
// is a circuit of two or more pieces, or a chip.
std::string WhyNotTemplate(std::span<const pixie::Entity> pieces);

// Saves `pieces` and the wires between them as a template named `name`, in `folder`, as
// <name>.json (the name made fit for a file name); a template of the same name is replaced. Nothing
// is saved when WhyNotTemplate says why not.
SaveReport SaveTemplate(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces,
                        std::string_view name, const std::filesystem::path& folder);

// The meta of a set of entities saved at `file` (a template, a circuit), read from the file's head
// alone, where the engine writes it: a list of large templates or circuits needs no more. Nothing when
// the head holds no whole meta object (the caller can still read the whole file).
std::optional<std::string> ReadMetaText(const std::filesystem::path& file);

// The templates in `folder`, by name; files that are not templates are left out. Each is read only as
// far as its meta (ReadMetaText).
std::vector<TemplateInfo> ListTemplates(const std::filesystem::path& folder);

// Turns a quarter clockwise (`turn`) or mirrors, in the template of `piece`'s chip saved in `folder`,
// the same piece: the one at its top of `piece`'s kind at its place there. The template's pieces lie in
// their file around the middle MakeChip took away: it is found from all of them, matched with the
// chip's. Nothing to do (ok, said so) when the chip has no template there.
SaveReport TurnInTemplate(pixie::World& world, pixie::Entity piece, bool turn, const std::filesystem::path& folder);

// Places a template or reusable library circuit at `file` as a chip at `at` (snapped to the grid),
// its content under new scene IDs inside it. Library references resolve before wrapping the chip.
// Returns the chip; none when the file/dependencies cannot be read, or it is a whole canvas.
std::vector<pixie::Entity> PlaceTemplate(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& file,
                                         pxPoint at);
