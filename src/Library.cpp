#include "Library.hpp"
#include "StarterCircuits.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Signals.hpp"
#include "CircuitWorld.hpp"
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
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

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

// The library's shelves (see Library.hpp), each a folder of saves/.
constexpr std::array<std::string_view, 4> kShelves = {"templates", "chips", "devices", "circuits"};

// Nesting is an implementation detail: both leaf and composite logic designs are chips.
std::string_view ShelfOf(bool whole, bool device) {
    return whole ? "circuits" : device ? "devices" : "chips";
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
        pxPoint at = entity.Has<Inside>() ? entity.Get<Inside>().position : entity.Get<pixie::Transform2D>().position;
        if (!entity.Has<Inside>()) if (const auto* moved = entity.TryGet<BoardDisplacement>()) at = at - moved->offset;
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
    std::map<std::uint64_t,pxVec2> displacements;
    for (const auto entity : level) if (!entity.Has<Inside>())
        if (const auto* moved = entity.TryGet<BoardDisplacement>()) displacements[pixie::AddToScene(entity)] = moved->offset;
    pixie::World scratch;
    const pixie::EntitiesReport read =
        pixie::ReadEntities(scratch, types, pixie::WriteEntities(world, types, level), pixie::SceneIds::Keep);
    for (pixie::Entity entity : read.entities) {
        if (const auto at = displacements.find(pixie::AddToScene(entity)); at != displacements.end())
            entity.Get<pixie::Transform2D>().position = entity.Get<pixie::Transform2D>().position - at->second;
        if (const auto* inside = entity.TryGet<Inside>()) {
            if (entity.Has<Piece>()) entity.Get<Piece>().portOrder = inside->port;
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

// Where circuits are read from when loading: the library's shelves in saves/ (`folder`), each file
// read once however many chips use it, or a bundle's circuits.
struct Source {
    std::filesystem::path folder;
    std::map<std::string, std::string> circuits;
    bool bundle = false;

    // Map nodes stay at the same address while recursive loads add more definitions.
    std::optional<std::string_view> Text(const std::string& name) {
        if (const auto found = circuits.find(name); found != circuits.end()) {
            return found->second;
        }
        if (bundle) {
            return std::nullopt;
        }
        for (const std::string_view shelf : kShelves) {
            if (std::optional<std::string> text = ReadText(FileFor(folder / shelf, name))) {
                return circuits.emplace(name, std::move(*text)).first->second;
            }
        }
        return std::nullopt;
    }

    struct Layout { bool preserveOrigin; std::string displayName; };
    std::map<std::string, Layout> layouts;

    const Layout& LayoutOf(const std::string& name) {
        if (const auto it = layouts.find(name); it != layouts.end()) return it->second;
        Layout layout{false, name};
        // A large design can reuse one cell thousands of times. Read its header only once.
        if (const auto text = Text(name)) {
            const auto header = pixie::ReadFragmentMeta(*text);
            const auto meta = header.ok ? Json::parse(header.meta, nullptr, false) : Json();
            if (meta.is_object()) {
                if (meta.contains("preserveOrigin") && meta.at("preserveOrigin").is_boolean())
                    layout.preserveOrigin = meta.at("preserveOrigin").get<bool>();
                if (meta.contains("displayName") && meta.at("displayName").is_string())
                    layout.displayName = meta.at("displayName").get<std::string>();
            }
        }
        return layouts.emplace(name, std::move(layout)).first->second;
    }
};

// Adds the level of the circuit `name` to the World, at the top, at its saved places, each chip in it
// filled with its circuit from `source`, down to the gates. On failure, sets `error`; what was made
// is in `made` either way, for the caller to remove.
std::vector<pixie::Entity> AddLevel(pixie::World& world, const pixie::ComponentTypes& types, Source& source,
                                    const std::string& name, std::set<std::string>& open, std::string& error,
                                    std::vector<pixie::Entity>& made) {
    if (open.contains(name)) {
        error = std::format("\"{}\" holds itself", name);
        return {};
    }
    const auto text = source.Text(name);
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
        const auto& layout = source.LayoutOf(ChipName(empty));
        const bool preserveOrigin = layout.preserveOrigin;
        pixie::Entity chip = MakeChip(world, inner, ChipName(empty), at.position, false, preserveOrigin);
        made.push_back(chip);
        chip.Get<pixie::Transform2D>().rotation = at.rotation;
        chip.Get<pixie::Transform2D>().scale = at.scale;
        chip.Get<Piece>().label = empty.Get<Piece>().label;
        // Its box as it was saved, if the player gave it another size.
        const Piece& saved = empty.Get<Piece>();
        if (saved.width > 0.0 && (saved.width != chip.Get<Piece>().width || saved.height != chip.Get<Piece>().height)) {
            ResizeChip(world, chip, saved.width, saved.height);
        }
        chip.Get<Piece>().inputPositions = saved.inputPositions;
        chip.Get<Piece>().outputPositions = saved.outputPositions;
        if (empty.Has<Chip>()) {
            chip.Get<Chip>().locked = empty.Get<Chip>().locked;
            chip.Get<Chip>().assembly = empty.Get<Chip>().assembly;
            chip.Get<Chip>().device = empty.Get<Chip>().device;
            chip.Get<Chip>().board = empty.Get<Chip>().board;
            if (chip.Get<Chip>().board) {
                chip.Get<Piece>().width = saved.width; chip.Get<Piece>().height = saved.height;
            }
        }
        if (preserveOrigin && empty.Has<Chip>()) {
            chip.Get<Chip>().contentScale = empty.Get<Chip>().contentScale;
            chip.Get<Chip>().contentCenter = empty.Get<Chip>().contentCenter;
        }
        chip.Get<Chip>().name = layout.displayName;
        // Only this level's wires can end at it.
        for (pixie::Entity other : level) {
            if (auto* wire = other.TryGet<Wire>()) {
                if (wire->from == empty.Id()) {
                    wire->from = chip.Id();
                }
                if (wire->to == empty.Id()) {
                    wire->to = chip.Id();
                }
            }
        }
        MarkWiresChanged(world);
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
    return folder.empty() ? folder : folder / "saves-v2";
}

SaveReport InitializeStarterLibrary(const std::filesystem::path& saves) {
    if (saves.empty()) return {false, "Could not find the player save folder."};
    std::error_code error;
    const bool exists = std::filesystem::exists(saves, error);
    if (error) return {false, "Could not inspect the starter save folder: " + error.message()};
    if (exists) return {true, {}};
    std::filesystem::create_directories(saves.parent_path(), error);
    if (error) return {false, "Could not create the player folder: " + error.message()};
    // Only the first creator owns initialization. A later run must not overwrite this library.
    if (!std::filesystem::create_directory(saves, error)) {
        return error ? SaveReport{false, "Could not create the starter library: " + error.message()} : SaveReport{true, {}};
    }
    std::filesystem::create_directory(saves / "chips", error);
    if (error) return {false, "Could not create the starter chips folder: " + error.message()};
    for (const auto& [name, text] : std::array{
             std::pair{std::string_view("half adder"), kStarter_half},
             std::pair{std::string_view("full adder"), kStarter_full}}) {
        std::ofstream file(saves / "chips" / (std::string(name) + ".json"), std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file) return {false, "Could not write the starter chip: " + std::string(name)};
    }
    return {true, {}};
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
        std::string_view shelf;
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
            bool device = false;
            Json uses = Json::array();
            std::vector<pixie::Entity> pieceList;
            for (const pixie::Entity entity : level) {
                if (entity.Has<Wire>()) {
                    ++wireCount;
                    continue;
                }
                ++pieceCount;
                pieceList.push_back(entity);
                device = device || (entity.Has<Piece>() && IsInterface(entity.Get<Piece>().kind));
                if (IsChip(entity) && std::find(uses.begin(), uses.end(), ChipName(entity)) == uses.end()) {
                    uses.push_back(ChipName(entity));
                }
            }
            const PinCounts pins = CountPins(world, pieceList);
            const Json meta = {{"kind", kCircuitKind}, {"name", circuit},       {"whole", isWhole},        {"pieces", pieceCount},
                               {"wires", wireCount},   {"inputs", pins.inputs}, {"outputs", pins.outputs}, {"uses", uses},
                               {"device", device}};
            written[circuit] = Written{WriteLevel(world, types, level, meta), signature, ShelfOf(isWhole, device)};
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
    const std::filesystem::path bundles = saves / "bundles";
    std::error_code error;
    std::filesystem::create_directories(bundles, error);
    Json bundle = {{"format", kBundleFormat}, {"version", kBundleVersion}, {"root", std::string(name)},
                   {"meta", Json::object()}, {"circuits", Json::object()}};
    for (const std::string& circuit : order) {
        // On its shelf, and on no other.
        for (const std::string_view shelf : kShelves) {
            if (shelf != written[circuit].shelf) {
                std::filesystem::remove(FileFor(saves / shelf, circuit), error);
            }
        }
        std::filesystem::create_directories(saves / written[circuit].shelf, error);
        const pixie::SceneReport report = pixie::SaveTextFile(written[circuit].text, FileFor(saves / written[circuit].shelf, circuit));
        if (!report.ok) {
            return {false, "Could not save: " + report.error};
        }
        bundle["circuits"][circuit] = Json::parse(written[circuit].text);
        if (circuit == name) bundle["meta"] = bundle["circuits"][circuit]["meta"];
    }
    if (const pixie::SceneReport report = pixie::SaveTextFile(bundle.dump(2) + "\n", FileFor(bundles, name)); !report.ok) {
        return {false, "Could not save the bundle: " + report.error};
    }
    const std::size_t inside = order.size() - 1;
    return {true, inside == 0 ? std::format("Saved \"{}\" in {}.", name, PathText(saves))
                              : std::format("Saved \"{}\" and the {} circuit{} inside it in {}.", name, inside, inside == 1 ? "" : "s",
                                            PathText(saves))};
}

std::filesystem::path LibraryFile(const std::filesystem::path& saves, std::string_view name) {
    std::error_code error;
    for (const std::string_view shelf : kShelves) {
        const std::filesystem::path file = FileFor(saves / shelf, name);
        if (std::filesystem::is_regular_file(file, error)) {
            return file;
        }
    }
    return {};
}

namespace {

// Older circuits can lack the device flag. Only that legacy case needs their entity data.
bool HasInterface(const Json& circuit) {
    const auto names = PieceKindNames();
    for (const Json& entity : circuit.value("entities", Json::array())) {
        const Json& piece = entity.value("components", Json::object()).value("Piece", Json::object());
        const std::string kind = piece.value("kind", std::string());
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] == kind && IsInterface(static_cast<PieceKind>(i))) return true;
        }
    }
    return false;
}

// Own metadata only: a same-named library entry may be newer, older, or unrelated. Our ordered
// packages place format/root before circuits; verify the first metadata belongs to that root.
// New packages carry top-level metadata. Legacy root-first packages also take this fast path.
std::optional<Json> BundleMeta(const std::filesystem::path& path) {
    if (const auto text = ReadMetaText(path)) {
        const Json meta = Json::parse(*text, nullptr, false);
        std::ifstream file(path, std::ios::binary);
        std::string head(64 * 1024, '\0');
        file.read(head.data(), static_cast<std::streamsize>(head.size()));
        head.resize(static_cast<std::size_t>(file.gcount()));
        const auto circuits = head.find("\"circuits\":");
        if (circuits != std::string::npos) {
            head.resize(circuits);
            const auto comma = head.find_last_not_of(" \t\r\n");
            if (comma != std::string::npos && head[comma] == ',') head.resize(comma);
            head += "}";
            const Json header = Json::parse(head, nullptr, false);
            if (header.is_object() && header.value("format", std::string()) == kBundleFormat &&
                header.value("version", 0) == kBundleVersion && meta.is_object() &&
                meta.value("name", std::string()) == header.value("root", std::string()) &&
                meta.value("kind", std::string()) == kCircuitKind) return meta;
        }
    }
    // Other legacy layouts are still supported; their real root may not be the first circuit.
    const auto text = ReadText(path);
    const Json bundle = text ? Json::parse(*text, nullptr, false) : Json();
    if (!bundle.is_object() || bundle.value("format", std::string()) != kBundleFormat ||
        bundle.value("version", 0) != kBundleVersion) return std::nullopt;
    const std::string root = bundle.value("root", std::string());
    const Json& circuits = bundle.value("circuits", Json::object());
    if (!circuits.is_object() || !circuits.contains(root) || !circuits[root].contains("meta")) return std::nullopt;
    return circuits[root]["meta"];
}

SaveInfo SaveFromMeta(const std::filesystem::path& path, std::string_view shelf, bool bundle, const Json& meta) {
    return {path, meta.value("name", path.stem().string()), std::string(shelf), bundle,
            meta.value("whole", false), meta.value("pieces", 0), meta.value("wires", 0),
            meta.value("device", shelf == "devices"), meta.value("inputs", 0), meta.value("outputs", 0), meta.value("chipDocument", false)};
}

} // namespace

std::vector<SaveInfo> ListSaves(const std::filesystem::path& saves) {
    std::vector<SaveInfo> library;
    std::vector<SaveInfo> bundles;
    std::error_code error;
    if (saves.empty()) {
        return library;
    }
    for (const std::string_view shelf : kShelves) {
        if (!std::filesystem::is_directory(saves / shelf, error)) {
            continue;
        }
        for (const auto& entry : std::filesystem::directory_iterator(saves / shelf, error)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            // The meta at the file's head, or else from the whole file.
            std::optional<Json> meta;
            if (const std::optional<std::string> head = ReadMetaText(entry.path())) {
                if (Json fields = Json::parse(*head, nullptr, false); fields.is_object()) {
                    meta = std::move(fields);
                }
            }
            if (!meta) {
                const std::optional<std::string> text = ReadText(entry.path());
                meta = text ? MetaOf(*text) : std::nullopt;
            }
            if (!meta || meta->value("kind", std::string()) != kCircuitKind) {
                continue;
            }
            SaveInfo info = SaveFromMeta(entry.path(), shelf, false, *meta);
            if (!info.whole && !meta->contains("device") && shelf == "circuits") {
                const auto text = ReadText(entry.path());
                const Json circuit = text ? Json::parse(*text, nullptr, false) : Json();
                info.device = circuit.is_object() && HasInterface(circuit);
            }
            library.push_back(info);
        }
    }
    if (std::filesystem::is_directory(saves / "bundles", error)) {
        for (const auto& entry : std::filesystem::directory_iterator(saves / "bundles", error)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            if (const auto meta = BundleMeta(entry.path()); meta && meta->is_object() &&
                meta->value("kind", std::string()) == kCircuitKind) {
                bundles.push_back(SaveFromMeta(entry.path(), "bundles", true, *meta));
            }
        }
    }
    const auto byName = [](const SaveInfo& a, const SaveInfo& b) { return a.name < b.name; };
    std::sort(library.begin(), library.end(), byName);
    std::sort(bundles.begin(), bundles.end(), byName);
    library.insert(library.end(), bundles.begin(), bundles.end());
    return library;
}

namespace {

Json ParseBundle(std::string_view text) {
    Json bundle = Json::parse(text, nullptr, false);
    if (!bundle.is_object() || !bundle.contains("format") || !bundle["format"].is_string() ||
        bundle["format"].get_ref<const std::string&>() != kBundleFormat ||
        !bundle.contains("version") || !bundle["version"].is_number_integer() || bundle["version"] != kBundleVersion ||
        !bundle.contains("root") || !bundle["root"].is_string() || !bundle.contains("circuits") ||
        !bundle["circuits"].is_object()) {
        return {};
    }
    return bundle;
}

Source BundleSource(const Json& bundle) {
    Source source;
    source.bundle = true;
    for (const auto& [name, circuit] : bundle["circuits"].items()) {
        source.circuits[name] = circuit.dump();
    }
    return source;
}

SaveReport LoadFromSource(pixie::World& world, const pixie::ComponentTypes& types, Source& source,
                          const std::string& name, std::optional<bool> expectedWhole, pxPoint at,
                          std::vector<pixie::Entity>& added) {
    const auto rootText = source.Text(name);
    const auto currentMeta = rootText ? MetaOf(*rootText) : std::nullopt;
    if (!currentMeta) {
        return {false, expectedWhole ? "The save changed since it was listed. Reopen Load and choose it again."
                                     : "The bundle has no readable root circuit."};
    }
    const bool whole = currentMeta->value("whole", false);
    if (expectedWhole && whole != *expectedWhole) {
        return {false, "The save changed since it was listed. Reopen Load and choose it again."};
    }

    // The circuit on screen, to take away once the saved one is built, if this one is whole.
    std::vector<pixie::Entity> old;
    if (whole) {
        world.Each<const Piece>([&](pixie::Entity entity, const Piece&) { old.push_back(entity); });
        world.Each<const Wire>([&](pixie::Entity entity, const Wire&) { old.push_back(entity); });
    }
    std::set<std::string> open;
    std::string error;
    std::vector<pixie::Entity> made;
    std::vector<pixie::Entity> level = AddLevel(world, types, source, name, open, error, made);
    if (!error.empty()) {
        for (pixie::Entity entity : made) {
            if (entity.IsAlive()) {
                for (pixie::Entity inner : ContentsOf(world, entity)) {
                    inner.Destroy();
                }
                entity.Destroy();
            }
        }
        return {false, std::format("Could not load \"{}\": {}.", name, error)};
    }
    for (pixie::Entity entity : old) {
        if (entity.IsAlive()) {
            entity.Destroy();
        }
    }

    // A part lands with its middle at `at`, as a paste does.
    if (!whole && !currentMeta->value("preserveOrigin", false)) {
        pxVec2 sum(0.0, 0.0);
        int count = 0;
        for (const pixie::Entity entity : level) {
            if (entity.Has<Piece>()) {
                sum += entity.Get<pixie::Transform2D>().position - pxPoint(0.0, 0.0);
                ++count;
            }
        }
        const pxPoint middle = pxPoint(0.0, 0.0) + (count > 0 ? sum / static_cast<double>(count) : pxVec2(0.0, 0.0));
        const pxVec2 moved = SnapToCircuitGrid(at) - SnapToCircuitGrid(middle);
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
    added = std::move(level);
    return {true, std::format("Loaded \"{}\"{}.", name, source.bundle ? " from its bundle" : "")};
}

} // namespace

SaveReport LoadFromLibrary(pixie::World& world, const pixie::ComponentTypes& types, const SaveInfo& save, pxPoint at,
                           std::vector<pixie::Entity>& added) {
    added.clear();
    if (save.bundle) {
        const auto text = ReadText(save.path);
        const Json bundle = text ? ParseBundle(*text) : Json();
        if (bundle.is_null()) {
            return {false, std::format("Could not load \"{}\": its bundle cannot be read.", save.name)};
        }
        if (bundle["root"].get_ref<const std::string&>() != save.name) {
            return {false, "The package changed since it was listed. Reopen Load and choose it again."};
        }
        Source source = BundleSource(bundle);
        return LoadFromSource(world, types, source, save.name, save.whole, at, added);
    }
    auto text = ReadText(save.path);
    if (!text) return {false, "Could not read the selected save."};
    Source source;
    // The shelf's folder is in saves/, where every shelf is.
    source.folder = save.path.parent_path().parent_path();
    source.circuits.emplace(save.name, std::move(*text));
    return LoadFromSource(world, types, source, save.name, save.whole, at, added);
}

SaveReport LoadCircuitBundle(pixie::World& world, const pixie::ComponentTypes& types, std::string_view text) {
    try {
        const Json bundle = ParseBundle(text);
        if (bundle.is_null()) return {false, "The circuit bundle cannot be read."};
        Source source = BundleSource(bundle);
        std::vector<pixie::Entity> added;
        return LoadFromSource(world, types, source, bundle["root"].get<std::string>(), std::nullopt, {0.0, 0.0}, added);
    } catch (const Json::exception& error) {
        return {false, std::format("Invalid circuit bundle: {}", error.what())};
    }
}

void ClearCircuit(pixie::World& world) {
    std::vector<pixie::Entity> doomed;
    world.Each<const Piece>([&](pixie::Entity entity, const Piece&) { doomed.push_back(entity); });
    world.Each<const Wire>([&](pixie::Entity entity, const Wire&) { doomed.push_back(entity); });
    for (pixie::Entity entity : doomed) {
        entity.Destroy();
    }
}

void RememberLast(const std::filesystem::path& saves, std::string_view name) {
    std::error_code error;
    std::filesystem::create_directories(saves, error);
    std::ofstream(saves / "last.txt", std::ios::binary) << name;
}

std::optional<std::string> LastSaved(const std::filesystem::path& saves) {
    std::ifstream file(saves / "last.txt", std::ios::binary);
    std::string name;
    if (!file || !std::getline(file, name) || name.empty()) {
        return std::nullopt;
    }
    return name;
}

SaveReport SaveChipDocument(pixie::World& world, const pixie::ComponentTypes& types, pixie::Entity chip,
                           std::string_view name, const std::filesystem::path& file, bool overwrite) {
    if (!chip.Has<Chip>() || name.empty() || file.empty()) return {false, "Choose a chip and a name first."};
    if (!overwrite && std::filesystem::exists(file)) return {false, "That chip already exists. Choose Overwrite or another name."};
    Json circuits = Json::object();
    std::map<std::string, std::string> definitions;
    std::set<entt::entity> visiting;
    const auto canonical = [](Json& document) {
        std::vector<Json> entities;
        for (const auto& entity : document["entities"]) entities.push_back(entity);
        const auto key = [](const Json& entity) {
            auto components = entity["components"];
            components.erase("Sprite"); components.erase("Shape"); components.erase("Path");
            if (components.contains("Wire")) {
                components["Wire"].erase("from"); components["Wire"].erase("to");
            }
            return components.dump();
        };
        std::stable_sort(entities.begin(), entities.end(), [&](const Json& a, const Json& b) { return key(a) < key(b); });
        std::map<std::string, std::string> ids;
        for (std::size_t i = 0; i < entities.size(); ++i) ids[entities[i]["id"].get<std::string>()] = std::format("{:016x}", i + 1);
        for (auto& entity : entities) {
            entity["id"] = ids.at(entity["id"].get<std::string>());
            if (entity["components"].contains("Wire")) {
                auto& wire = entity["components"]["Wire"];
                wire["from"] = ids.at(wire["from"].get<std::string>());
                wire["to"] = ids.at(wire["to"].get<std::string>());
            }
        }
        document["entities"] = entities;
        auto identity = document["entities"];
        for (auto& entity : identity) {
            entity["components"].erase("Sprite"); entity["components"].erase("Shape"); entity["components"].erase("Path");
        }
        return identity.dump();
    };
    try {
        std::function<std::string(pixie::Entity, bool)> visit = [&](pixie::Entity of, bool root) -> std::string {
            if (visiting.size() >= 64 || !visiting.insert(of.Id()).second) throw std::runtime_error("cyclic or excessive chip nesting");
            const auto level = LevelOf(world, of);
            Json uses = Json::array();
            std::map<std::string, std::string> references;
            int pieces = 0, wires = 0;
            bool device = false;
            for (const auto entity : level) {
                if (entity.Has<Wire>()) { ++wires; continue; }
                ++pieces;
                device = device || IsInterface(entity.Get<Piece>().kind);
                if (entity.Has<Chip>()) {
                    const auto dependency = visit(entity, false);
                    references[std::format("{:016x}", pixie::AddToScene(entity))] = dependency;
                    if (std::find(uses.begin(), uses.end(), dependency) == uses.end()) uses.push_back(dependency);
                }
            }
            if (pieces == 0) throw std::runtime_error("a chip needs at least one piece");
            device = of.Get<Chip>().device;
            const auto pins = CountPins(world, level);
            Json meta = {{"kind", "circuit"}, {"whole", false}, {"chipDocument", root}, {"preserveOrigin", true}, {"board", of.Get<Chip>().board}, {"contentScale", of.Get<Chip>().contentScale}, {"name", ""}, {"displayName", root ? std::string(name) : of.Get<Chip>().name},
                {"pieces", pieces}, {"wires", wires}, {"inputs", pins.inputs}, {"outputs", pins.outputs}, {"device", device}, {"uses", uses}};
            auto document = Json::parse(WriteLevel(world, types, level, meta));
            document["meta"]["contentCenter"] = {of.Get<Chip>().contentCenter.x, of.Get<Chip>().contentCenter.y};
            for (auto& entity : document["entities"]) {
                const auto id = entity["id"].get<std::string>();
                if (references.contains(id)) entity["components"]["Chip"]["name"] = references.at(id);
            }
            const auto signature = canonical(document);
            visiting.erase(of.Id());
            if (!root && definitions.contains(signature)) return definitions.at(signature);
            std::string key = root ? std::string(name) : "definition-" + std::to_string(circuits.size() + 1);
            while (!root && (key == name || circuits.contains(key))) key += "-";
            document["meta"]["name"] = key;
            definitions[signature] = key;
            circuits[key] = std::move(document);
            return key;
        };
        const auto root = visit(chip, true);
        auto meta = circuits[root]["meta"];
        const auto box = Json::parse(pixie::WriteEntities(world, types, std::vector<pixie::Entity>{chip}));
        meta["chipBox"] = box["entities"][0]["components"]["Piece"];
        circuits[root]["meta"] = meta;
        const Json package = {{"format", kBundleFormat}, {"version", kBundleVersion}, {"root", root}, {"meta", meta}, {"circuits", circuits}};
        std::filesystem::create_directories(file.parent_path());
        auto pending = file; pending += ".pending-" + std::to_string(pixie::NewSceneId());
        auto backup = file; backup += ".backup-" + std::to_string(pixie::NewSceneId());
        const auto written = pixie::SaveTextFile(package.dump() + "\n", pending);
        if (!written.ok) return {false, "Could not save chip: " + written.error};
        const bool replacing = std::filesystem::exists(file);
        if (replacing && !overwrite) { std::filesystem::remove(pending); return {false, "That name is already in use."}; }
        if (replacing) std::filesystem::rename(file, backup);
        try { std::filesystem::rename(pending, file); }
        catch (...) { if (replacing) std::filesystem::rename(backup, file); std::filesystem::remove(pending); throw; }
        if (replacing) std::filesystem::remove(backup);
        return {true, std::format("Saved chip \"{}\".", name)};
    } catch (const std::exception& error) { return {false, "Could not save chip: " + std::string(error.what())}; }
}
