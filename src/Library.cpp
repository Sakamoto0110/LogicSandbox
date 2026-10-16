#include "Library.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Sandbox.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Shape.hpp"
#include "pixie/runtime/Sprite.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/UserData.hpp"
#include "pixie/runtime/World.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>

namespace {

using Json = nlohmann::ordered_json;

constexpr std::string_view kCircuitKind = "circuit";
constexpr std::string_view kBundleFormat = "logic-circuit-bundle";
constexpr int kBundleVersion = 1;

std::optional<std::string> ReadText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::nullopt;
    }
    std::ostringstream read;
    read << file.rdbuf();
    return std::move(read).str();
}

std::string PathText(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

std::filesystem::path FileFor(const std::filesystem::path& folder, std::string_view name) {
    const std::string file = pixie::UserDataFolderName(name) + ".json";
    return folder / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(file.data()), file.size()));
}

bool IsChip(pixie::Entity entity) {
    const auto* piece = entity.TryGet<Piece>();
    return piece != nullptr && piece->kind == PieceKind::Chip;
}

std::string ChipName(pixie::Entity chip) {
    return chip.Has<Chip>() ? chip.Get<Chip>().name : chip.Get<Piece>().label;
}

// A chip's own level: the pieces right inside it, then the wires between them.
std::vector<pixie::Entity> LevelOf(pixie::World& world, pixie::Entity chip) {
    std::vector<pixie::Entity> pieces;
    std::vector<pixie::Entity> wires;
    for (const auto [id, inside] : world.Registry().view<const Inside>().each()) {
        if (inside.chip != chip.Id()) {
            continue;
        }
        if (world.Registry().all_of<Piece>(id)) {
            pieces.push_back(world.Wrap(id));
        } else if (world.Registry().all_of<Wire>(id)) {
            wires.push_back(world.Wrap(id));
        }
    }
    pieces.insert(pieces.end(), wires.begin(), wires.end());
    return pieces;
}

// The pieces at the top among `pieces` (none: every piece at the top), then the wires at the top
// between them.
std::vector<pixie::Entity> TopLevel(pixie::World& world, std::span<const pixie::Entity> pieces) {
    std::set<entt::entity> chosen;
    std::vector<pixie::Entity> level;
    const auto take = [&](pixie::Entity entity) {
        if (entity.IsAlive() && entity.Has<Piece>() && !entity.Has<Inside>() && chosen.insert(entity.Id()).second) {
            level.push_back(entity);
        }
    };
    if (pieces.empty()) {
        world.Each<const Piece>([&](pixie::Entity entity, const Piece&) { take(entity); });
    } else {
        for (const pixie::Entity piece : pieces) {
            take(piece);
        }
    }
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (!entity.Has<Inside>() && chosen.contains(wire.from) && chosen.contains(wire.to)) {
            level.push_back(entity);
        }
    });
    return level;
}

// What a level holds, to tell two chips of one name apart: each piece's kind, inputs, label, and place
// in its level, and the wires' count.
std::string Signature(std::span<const pixie::Entity> level) {
    std::vector<std::string> parts;
    int wires = 0;
    for (const pixie::Entity entity : level) {
        if (entity.Has<Wire>()) {
            ++wires;
            continue;
        }
        const Piece& piece = entity.Get<Piece>();
        const pxPoint at = entity.Has<Inside>() ? entity.Get<Inside>().position : entity.Get<pixie::Transform2D>().position;
        parts.push_back(std::format("{}/{}/{}/{}/{:.0f},{:.0f}", static_cast<int>(piece.kind), piece.inputs, piece.label,
                                    IsChip(entity) ? ChipName(entity) : std::string(), at.x, at.y));
    }
    std::sort(parts.begin(), parts.end());
    std::string signature = std::format("{} wires", wires);
    for (const std::string& part : parts) {
        signature += ";" + part;
    }
    return signature;
}

// `level` as a circuit file: each entity at its place in the level's space (inside a chip, the chip's
// content space), shown, and each chip in it written empty, naming its circuit.
std::string WriteLevel(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> level,
                       const Json& meta) {
    pixie::World scratch;
    const pixie::EntitiesReport read =
        pixie::ReadEntities(scratch, types, pixie::WriteEntities(world, types, level), pixie::SceneIds::Keep);
    for (pixie::Entity entity : read.entities) {
        if (const auto* inside = entity.TryGet<Inside>()) {
            auto& transform = entity.Get<pixie::Transform2D>();
            transform = entity.Has<Wire>() ? pixie::Transform2D{} : LocalTransform(*inside);
            entity.Remove<Inside>();
        }
        if (auto* sprite = entity.TryGet<pixie::Sprite>()) {
            sprite->visible = true;
        }
        if (auto* shape = entity.TryGet<pixie::Shape>()) {
            shape->visible = true;
        }
        if (auto* path = entity.TryGet<pixie::Path>()) {
            path->visible = true;
        }
    }
    return pixie::WriteEntities(scratch, types, read.entities, meta.dump());
}

// Where circuits are read from when loading: the library's folder, or a bundle's circuits.
struct Source {
    std::filesystem::path folder;
    std::map<std::string, std::string> circuits;
    bool bundle = false;

    std::optional<std::string> Text(const std::string& name) const {
        if (bundle) {
            const auto found = circuits.find(name);
            return found == circuits.end() ? std::nullopt : std::optional<std::string>(found->second);
        }
        return ReadText(FileFor(folder, name));
    }
};

// Adds the level of the circuit `name` to the World, at the top, at its saved places, each chip in it
// filled with its circuit from `source`, down to the gates. On failure, sets `error`; what was made
// is in `made` either way, for the caller to remove.
std::vector<pixie::Entity> AddLevel(pixie::World& world, const pixie::ComponentTypes& types, const Source& source,
                                    const std::string& name, std::set<std::string>& open, std::string& error,
                                    std::vector<pixie::Entity>& made) {
    if (open.contains(name)) {
        error = std::format("\"{}\" holds itself", name);
        return {};
    }
    const std::optional<std::string> text = source.Text(name);
    if (!text) {
        error = std::format("the circuit \"{}\" is not in the {}", name, source.bundle ? "bundle" : "library");
        return {};
    }
    const pixie::EntitiesReport read = pixie::ReadEntities(world, types, *text, pixie::SceneIds::New);
    if (!read.ok) {
        error = std::format("\"{}\" cannot be read: {}", name, read.error);
        return {};
    }
    made.insert(made.end(), read.entities.begin(), read.entities.end());
    std::vector<pixie::Entity> level = read.entities;
    open.insert(name);
    for (pixie::Entity& entity : level) {
        if (!IsChip(entity)) {
            continue;
        }
        // An empty chip names its circuit: build that, as a chip of its own, where this one is.
        const pixie::Entity empty = entity;
        const std::vector<pixie::Entity> inner = AddLevel(world, types, source, ChipName(empty), open, error, made);
        if (!error.empty()) {
            return {};
        }
        for (pixie::Entity piece : inner) {
            if (piece.Has<Piece>()) {
                UpdateLook(piece, false);
            }
        }
        const pixie::Transform2D at = empty.Get<pixie::Transform2D>();
        pixie::Entity chip = MakeChip(world, inner, ChipName(empty), at.position);
        made.push_back(chip);
        chip.Get<pixie::Transform2D>().rotation = at.rotation;
        chip.Get<pixie::Transform2D>().scale = at.scale;
        chip.Get<Piece>().label = empty.Get<Piece>().label;
        world.Each<Wire>([&](pixie::Entity, Wire& wire) {
            if (wire.from == empty.Id()) {
                wire.from = chip.Id();
            }
            if (wire.to == empty.Id()) {
                wire.to = chip.Id();
            }
        });
        pixie::Entity(empty).Destroy();
        entity = chip;
    }
    open.erase(name);
    return level;
}

std::optional<Json> MetaOf(std::string_view text) {
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(text);
    if (!meta.ok) {
        return std::nullopt;
    }
    Json fields = Json::parse(meta.meta.empty() ? "{}" : meta.meta, nullptr, false);
    if (!fields.is_object()) {
        return std::nullopt;
    }
    return fields;
}

} // namespace

std::filesystem::path SavesFolder(std::string_view projectName) {
    const std::filesystem::path folder = pixie::UserDataFolder(projectName);
    return folder.empty() ? folder : folder / "saves";
}

std::string WhyNotSaved(pixie::World& world, std::span<const pixie::Entity> pieces, std::string_view what) {
    const std::vector<pixie::Entity> top = TopLevel(world, pieces);
    const auto pieceCount = std::count_if(top.begin(), top.end(), [](pixie::Entity e) { return e.Has<Piece>(); });
    if (pieceCount == 0) {
        return pieces.empty() ? "Nothing to save: the circuit is empty." : "Select pieces to save first.";
    }
    if (pieceCount == 1 && !IsChip(top.front())) {
        return std::format("Not saved: a lone {} is already in the hotbar. A {} is a circuit of two or more pieces, or a chip.",
                           DisplayName(top.front().Get<Piece>().kind), what);
    }
    return {};
}

SaveReport SaveToLibrary(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces,
                         std::string_view name, const std::filesystem::path& saves) {
    if (std::string why = WhyNotSaved(world, pieces, "save"); !why.empty()) {
        return {false, std::move(why)};
    }
    if (pixie::UserDataFolderName(name).empty()) {
        return {false, "A save needs a name."};
    }
    if (saves.empty()) {
        return {false, "Could not save: there is no folder for player files."};
    }
    const bool whole = pieces.empty();
    const std::vector<pixie::Entity> top = TopLevel(world, pieces);
    // A lone chip is saved as what it holds.
    const std::vector<pixie::Entity> root = !whole && top.size() == 1 && IsChip(top.front()) ? LevelOf(world, top.front()) : top;

    // Every circuit, once, from the root down: its file, and what it holds to tell two chips apart.
    struct Written {
        std::string text;
        std::string signature;
    };
    std::map<std::string, Written> written;
    std::vector<std::string> order;
    std::string clash;
    const std::function<void(const std::string&, const std::vector<pixie::Entity>&, bool)> add =
        [&](const std::string& circuit, const std::vector<pixie::Entity>& level, bool isWhole) {
            const std::string signature = Signature(level);
            if (const auto found = written.find(circuit); found != written.end()) {
                if (found->second.signature != signature && clash.empty()) {
                    clash = circuit;
                }
                return;
            }
            int pieceCount = 0;
            int wireCount = 0;
            Json uses = Json::array();
            std::vector<pixie::Entity> pieceList;
            for (const pixie::Entity entity : level) {
                if (entity.Has<Wire>()) {
                    ++wireCount;
                    continue;
                }
                ++pieceCount;
                pieceList.push_back(entity);
                if (IsChip(entity) && std::find(uses.begin(), uses.end(), ChipName(entity)) == uses.end()) {
                    uses.push_back(ChipName(entity));
                }
            }
            const PinCounts pins = CountPins(world, pieceList);
            const Json meta = {{"kind", kCircuitKind}, {"name", circuit},       {"whole", isWhole},        {"pieces", pieceCount},
                               {"wires", wireCount},   {"inputs", pins.inputs}, {"outputs", pins.outputs}, {"uses", uses}};
            written[circuit] = Written{WriteLevel(world, types, level, meta), signature};
            order.push_back(circuit);
            for (const pixie::Entity entity : level) {
                if (IsChip(entity)) {
                    add(ChipName(entity), LevelOf(world, entity), false);
                }
            }
        };
    add(std::string(name), root, whole);
    if (!clash.empty()) {
        return {false, clash == name ? std::format("Not saved: \"{}\" is also a circuit inside this one; choose another name.", name)
                                     : std::format("Not saved: two chips called \"{}\" hold different circuits.", clash)};
    }

    // The library, then the bundle.
    const std::filesystem::path circuits = saves / "circuits";
    const std::filesystem::path bundles = saves / "bundles";
    std::error_code error;
    std::filesystem::create_directories(circuits, error);
    std::filesystem::create_directories(bundles, error);
    Json bundle = {{"format", kBundleFormat}, {"version", kBundleVersion}, {"root", std::string(name)}, {"circuits", Json::object()}};
    for (const std::string& circuit : order) {
        const pixie::SceneReport report = pixie::SaveTextFile(written[circuit].text, FileFor(circuits, circuit));
        if (!report.ok) {
            return {false, "Could not save: " + report.error};
        }
        bundle["circuits"][circuit] = Json::parse(written[circuit].text);
    }
    if (const pixie::SceneReport report = pixie::SaveTextFile(bundle.dump(2) + "\n", FileFor(bundles, name)); !report.ok) {
        return {false, "Could not save the bundle: " + report.error};
    }
    const std::size_t inside = order.size() - 1;
    return {true, inside == 0 ? std::format("Saved \"{}\" in {}.", name, PathText(saves))
                              : std::format("Saved \"{}\" and the {} circuit{} inside it in {}.", name, inside, inside == 1 ? "" : "s",
                                            PathText(saves))};
}

std::vector<SaveInfo> ListSaves(const std::filesystem::path& saves) {
    std::vector<SaveInfo> library;
    std::vector<SaveInfo> bundles;
    std::error_code error;
    if (saves.empty()) {
        return library;
    }
    if (std::filesystem::is_directory(saves / "circuits", error)) {
        for (const auto& entry : std::filesystem::directory_iterator(saves / "circuits", error)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            const std::optional<std::string> text = ReadText(entry.path());
            const std::optional<Json> meta = text ? MetaOf(*text) : std::nullopt;
            if (!meta || meta->value("kind", std::string()) != kCircuitKind) {
                continue;
            }
            library.push_back(SaveInfo{entry.path(), meta->value("name", entry.path().stem().string()), false, meta->value("whole", false),
                                       meta->value("pieces", 0), meta->value("wires", 0)});
        }
    }
    if (std::filesystem::is_directory(saves / "bundles", error)) {
        for (const auto& entry : std::filesystem::directory_iterator(saves / "bundles", error)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            const std::optional<std::string> text = ReadText(entry.path());
            const Json bundle = text ? Json::parse(*text, nullptr, false) : Json();
            if (!bundle.is_object() || bundle.value("format", std::string()) != kBundleFormat || !bundle.contains("circuits")) {
                continue;
            }
            const std::string root = bundle.value("root", std::string());
            const Json& circuits = bundle["circuits"];
            if (!circuits.is_object() || !circuits.contains(root) || !circuits[root].contains("meta")) {
                continue;
            }
            const Json& meta = circuits[root]["meta"];
            bundles.push_back(SaveInfo{entry.path(), root, true, meta.value("whole", false), meta.value("pieces", 0), meta.value("wires", 0)});
        }
    }
    const auto byName = [](const SaveInfo& a, const SaveInfo& b) { return a.name < b.name; };
    std::sort(library.begin(), library.end(), byName);
    std::sort(bundles.begin(), bundles.end(), byName);
    library.insert(library.end(), bundles.begin(), bundles.end());
    return library;
}

SaveReport LoadFromLibrary(pixie::World& world, const pixie::ComponentTypes& types, const SaveInfo& save, pxPoint at,
                           std::vector<pixie::Entity>& added) {
    added.clear();
    Source source;
    if (save.bundle) {
        const std::optional<std::string> text = ReadText(save.path);
        const Json bundle = text ? Json::parse(*text, nullptr, false) : Json();
        if (!bundle.is_object() || bundle.value("format", std::string()) != kBundleFormat || !bundle["circuits"].is_object()) {
            return {false, std::format("Could not load \"{}\": its bundle cannot be read.", save.name)};
        }
        source.bundle = true;
        for (const auto& [name, circuit] : bundle["circuits"].items()) {
            source.circuits[name] = circuit.dump();
        }
    } else {
        source.folder = save.path.parent_path();
    }

    // The circuit on screen, to take away once the saved one is built, if this one is whole.
    std::vector<pixie::Entity> old;
    if (save.whole) {
        world.Each<const Piece>([&](pixie::Entity entity, const Piece&) { old.push_back(entity); });
        world.Each<const Wire>([&](pixie::Entity entity, const Wire&) { old.push_back(entity); });
    }
    std::set<std::string> open;
    std::string error;
    std::vector<pixie::Entity> made;
    std::vector<pixie::Entity> level = AddLevel(world, types, source, save.name, open, error, made);
    if (!error.empty()) {
        for (pixie::Entity entity : made) {
            if (entity.IsAlive()) {
                for (pixie::Entity inner : ContentsOf(world, entity)) {
                    inner.Destroy();
                }
                entity.Destroy();
            }
        }
        return {false, std::format("Could not load \"{}\": {}.", save.name, error)};
    }
    for (pixie::Entity entity : old) {
        if (entity.IsAlive()) {
            entity.Destroy();
        }
    }

    // A part lands with its middle at `at`, as a paste does.
    if (!save.whole) {
        pxVec2 sum(0.0, 0.0);
        int count = 0;
        for (const pixie::Entity entity : level) {
            if (entity.Has<Piece>()) {
                sum += entity.Get<pixie::Transform2D>().position - pxPoint(0.0, 0.0);
                ++count;
            }
        }
        const pxPoint middle = pxPoint(0.0, 0.0) + (count > 0 ? sum / static_cast<double>(count) : pxVec2(0.0, 0.0));
        const pxVec2 moved = Sandbox::Snap(at) - Sandbox::Snap(middle);
        for (pixie::Entity entity : level) {
            if (auto* wire = entity.TryGet<Wire>()) {
                for (pxPoint& bend : wire->bends) {
                    bend = bend + moved;
                }
            } else if (entity.Has<Piece>()) {
                auto& transform = entity.Get<pixie::Transform2D>();
                transform.position = transform.position + moved;
                world.ResetInterpolation(entity);
            }
        }
    }
    added = level;
    return {true, std::format("Loaded \"{}\"{}.", save.name, save.bundle ? " from its bundle" : "")};
}

void ClearCircuit(pixie::World& world) {
    std::vector<pixie::Entity> doomed;
    world.Each<const Piece>([&](pixie::Entity entity, const Piece&) { doomed.push_back(entity); });
    world.Each<const Wire>([&](pixie::Entity entity, const Wire&) { doomed.push_back(entity); });
    for (pixie::Entity entity : doomed) {
        entity.Destroy();
    }
}
