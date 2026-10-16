#include "Saves.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Sandbox.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/UserData.hpp"
#include "pixie/runtime/World.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>
#include <vector>

namespace {

constexpr std::string_view kCircuitKind = "circuit";

// The circuit's entities: every piece, then every wire.
std::vector<pixie::Entity> CircuitEntities(pixie::World& world, int& pieces, int& wires) {
    std::vector<pixie::Entity> entities;
    pieces = 0;
    wires = 0;
    world.Each<const Piece>([&](pixie::Entity entity, const Piece&) {
        entities.push_back(entity);
        ++pieces;
    });
    world.Each<const Wire>([&](pixie::Entity entity, const Wire&) {
        entities.push_back(entity);
        ++wires;
    });
    return entities;
}

// `pieces` that are pieces, then the wires whose two ends are among them.
std::vector<pixie::Entity> PartEntities(pixie::World& world, std::span<const pixie::Entity> pieces, int& pieceCount, int& wireCount) {
    std::vector<pixie::Entity> entities;
    pieceCount = 0;
    wireCount = 0;
    const auto inside = [&](entt::entity id) {
        return std::any_of(pieces.begin(), pieces.end(), [&](pixie::Entity p) { return p.Id() == id; });
    };
    for (const pixie::Entity piece : pieces) {
        if (piece.IsAlive() && piece.TryGet<Piece>() != nullptr) {
            entities.push_back(piece);
            ++pieceCount;
        }
    }
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (!entity.Has<Inside>() && inside(wire.from) && inside(wire.to)) {
            entities.push_back(entity);
            ++wireCount;
        }
    });
    return WithContents(world, entities);
}

// The text of the file at `path`, or nothing when it cannot be opened.
std::optional<std::string> ReadText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::nullopt;
    }
    std::ostringstream read;
    read << file.rdbuf();
    return std::move(read).str();
}

// The meta object of a set of entities' text, when it is one this engine reads.
std::optional<nlohmann::json> MetaOf(std::string_view text) {
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(text);
    if (!meta.ok) {
        return std::nullopt;
    }
    nlohmann::json fields = nlohmann::json::parse(meta.meta.empty() ? "{}" : meta.meta, nullptr, false);
    if (!fields.is_object()) {
        return std::nullopt;
    }
    return fields;
}

} // namespace

std::filesystem::path CircuitPath(std::string_view projectName) {
    const std::filesystem::path folder = pixie::UserDataFolder(projectName);
    return folder.empty() ? folder : folder / "circuit.json";
}

SaveReport SaveCircuit(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& path) {
    if (path.empty()) {
        return {false, "Could not save the circuit: there is no folder for player files."};
    }
    int pieces = 0;
    int wires = 0;
    const std::vector<pixie::Entity> entities = CircuitEntities(world, pieces, wires);
    const std::string meta = std::format(R"({{"kind": "{}", "pieces": {}, "wires": {}}})", kCircuitKind, pieces, wires);
    const pixie::SceneReport report = pixie::SaveTextFile(pixie::WriteEntities(world, types, entities, meta), path);
    if (!report.ok) {
        return {false, "Could not save the circuit: " + report.error};
    }
    return {true, "Circuit saved."};
}

SaveReport LoadCircuit(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& path) {
    std::error_code error;
    if (path.empty() || !std::filesystem::is_regular_file(path, error)) {
        return {false, "No saved circuit yet: Ctrl + S saves one."};
    }
    const std::optional<std::string> read = ReadText(path);
    if (!read) {
        return {false, "Could not load the circuit: its file cannot be opened."};
    }
    const std::string& text = *read;

    // Check it before anything is removed: a set of entities, and a circuit.
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(text);
    if (!meta.ok) {
        return {false, "Could not load the circuit: " + meta.error};
    }
    const nlohmann::json fields = nlohmann::json::parse(meta.meta.empty() ? "{}" : meta.meta, nullptr, false);
    if (!fields.is_object() || fields.value("kind", std::string()) != kCircuitKind) {
        return {false, "Could not load the circuit: the file holds something else."};
    }

    // The circuit as it is, to bring back if the saved one cannot be read; then out with it.
    int pieces = 0;
    int wires = 0;
    const std::vector<pixie::Entity> current = CircuitEntities(world, pieces, wires);
    const std::string kept = pixie::WriteEntities(world, types, current);
    for (pixie::Entity entity : current) {
        entity.Destroy();
    }

    const pixie::EntitiesReport loaded = pixie::ReadEntities(world, types, text, pixie::SceneIds::Keep);
    if (!loaded.ok) {
        pixie::ReadEntities(world, types, kept, pixie::SceneIds::Keep);
        return {false, "Could not load the circuit: " + loaded.error};
    }
    return {true, "Circuit loaded."};
}

Copy CopyPieces(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces) {
    Copy copy;
    const std::vector<pixie::Entity> entities = PartEntities(world, pieces, copy.pieces, copy.wires);
    const std::string meta = std::format(R"({{"kind": "copy", "pieces": {}, "wires": {}}})", copy.pieces, copy.wires);
    copy.text = pixie::WriteEntities(world, types, entities, meta);
    return copy;
}

std::vector<pixie::Entity> PasteCopy(pixie::World& world, const pixie::ComponentTypes& types, std::string_view text,
                                     std::optional<pxPoint> at, pxVec2 offset) {
    const pixie::EntitiesReport report = pixie::ReadEntities(world, types, text, pixie::SceneIds::New);
    if (!report.ok) {
        return {};
    }
    std::vector<pixie::Entity> top;
    for (const pixie::Entity entity : report.entities) {
        if (!entity.Has<Inside>()) {
            top.push_back(entity);
        } else if (entity.Has<Piece>()) {
            UpdateLook(entity, false);
        }
    }
    std::vector<pixie::Entity> pieces;
    pxVec2 sum(0.0, 0.0);
    for (const pixie::Entity entity : top) {
        if (entity.TryGet<Piece>() != nullptr) {
            pieces.push_back(entity);
            sum += entity.Get<pixie::Transform2D>().position - pxPoint(0.0, 0.0);
        }
    }
    pxVec2 moved = offset;
    if (at && !pieces.empty()) {
        const pxPoint middle = pxPoint(0.0, 0.0) + sum / static_cast<double>(pieces.size());
        moved = Sandbox::Snap(*at) - Sandbox::Snap(middle);
    }
    for (pixie::Entity piece : pieces) {
        auto& transform = piece.Get<pixie::Transform2D>();
        transform.position = transform.position + moved;
        world.ResetInterpolation(piece);
        UpdateLook(piece, false);
    }
    for (pixie::Entity entity : top) {
        if (auto* wire = entity.TryGet<Wire>()) {
            for (pxPoint& bend : wire->bends) {
                bend = bend + moved;
            }
            RouteAgain(world, entity);
            if (auto* path = entity.TryGet<pixie::Path>()) {
                path->color = kLow;
                path->fillColor = kLow;
                path->fill = 0.0;
            }
        }
    }
    return top;
}

PinCounts CountPins(pixie::World&, std::span<const pixie::Entity> pieces) {
    PinCounts counts;
    for (const pixie::Entity piece : pieces) {
        if (const auto* p = piece.IsAlive() ? piece.TryGet<Piece>() : nullptr) {
            counts.inputs += IsInputPort(p->kind) ? 1 : 0;
            counts.outputs += IsOutputPort(p->kind) ? 1 : 0;
        }
    }
    return counts;
}

std::filesystem::path TemplatesFolder(std::string_view projectName) {
    const std::filesystem::path folder = pixie::UserDataFolder(projectName);
    return folder.empty() ? folder : folder / "templates";
}

std::string WhyNotTemplate(std::span<const pixie::Entity> pieces) {
    if (pieces.empty()) {
        return "Select pieces to make a template first.";
    }
    if (pieces.size() == 1 && pieces.front().Has<Piece>() && pieces.front().Get<Piece>().kind != PieceKind::Chip) {
        return std::format("Not saved: a lone {} is already in the hotbar. A template is a circuit of two or more pieces, or a chip.",
                           DisplayName(pieces.front().Get<Piece>().kind));
    }
    return {};
}

SaveReport SaveTemplate(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces,
                        std::string_view name, const std::filesystem::path& folder) {
    if (std::string why = WhyNotTemplate(pieces); !why.empty()) {
        return {false, std::move(why)};
    }
    const std::string file = pixie::UserDataFolderName(name);
    if (file.empty()) {
        return {false, "A template needs a name."};
    }
    if (folder.empty()) {
        return {false, "Could not save the template: there is no folder for player files."};
    }
    int pieceCount = 0;
    int wireCount = 0;
    const std::vector<pixie::Entity> entities = PartEntities(world, pieces, pieceCount, wireCount);
    if (pieceCount == 0) {
        return {false, "Select pieces to make a template first."};
    }
    const PinCounts pins = CountPins(world, pieces);
    const nlohmann::json meta = {{"kind", "template"}, {"name", std::string(name)}, {"inputs", pins.inputs},
                                 {"outputs", pins.outputs}, {"pieces", pieceCount}, {"wires", wireCount}};
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const pixie::SceneReport report = pixie::SaveTextFile(pixie::WriteEntities(world, types, entities, meta.dump()), folder / (file + ".json"));
    if (!report.ok) {
        return {false, "Could not save the template: " + report.error};
    }
    return {true, std::format("Template \"{}\" saved: {} {}, {} {}.", name, pins.inputs, pins.inputs == 1 ? "input" : "inputs",
                              pins.outputs, pins.outputs == 1 ? "output" : "outputs")};
}

std::vector<TemplateInfo> ListTemplates(const std::filesystem::path& folder) {
    std::vector<TemplateInfo> templates;
    std::error_code error;
    if (folder.empty() || !std::filesystem::is_directory(folder, error)) {
        return templates;
    }
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") {
            continue;
        }
        const std::optional<std::string> text = ReadText(entry.path());
        const std::optional<nlohmann::json> meta = text ? MetaOf(*text) : std::nullopt;
        if (!meta || meta->value("kind", std::string()) != "template") {
            continue;
        }
        templates.push_back(TemplateInfo{entry.path(), meta->value("name", entry.path().stem().string()), meta->value("inputs", 0),
                                         meta->value("outputs", 0), meta->value("pieces", 0), meta->value("wires", 0)});
    }
    std::sort(templates.begin(), templates.end(), [](const TemplateInfo& a, const TemplateInfo& b) { return a.name < b.name; });
    return templates;
}

std::vector<pixie::Entity> PlaceTemplate(pixie::World& world, const pixie::ComponentTypes& types, const std::filesystem::path& file,
                                         pxPoint at) {
    const std::optional<std::string> text = ReadText(file);
    if (!text) {
        return {};
    }
    const std::optional<nlohmann::json> meta = MetaOf(*text);
    const pixie::EntitiesReport report = pixie::ReadEntities(world, types, *text, pixie::SceneIds::New);
    if (!report.ok) {
        return {};
    }
    for (pixie::Entity entity : report.entities) {
        if (entity.Has<Piece>()) {
            UpdateLook(entity, false);
        }
    }
    const std::string name = meta ? meta->value("name", file.stem().string()) : file.stem().string();
    return {MakeChip(world, report.entities, name, Sandbox::Snap(at))};
}
