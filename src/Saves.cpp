#include "Saves.hpp"

#include "Chips.hpp"
#include "CircuitBoard.hpp"
#include "Library.hpp"
#include "Pieces.hpp"
#include "CircuitWorld.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/UserData.hpp"
#include "pixie/runtime/World.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <fstream>
#include <sstream>
#include <vector>
#include <set>

namespace {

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
        if (inside(wire.from) && inside(wire.to)) {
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

Copy CopyPieces(pixie::World& world, const pixie::ComponentTypes& types, std::span<const pixie::Entity> pieces) {
    Copy copy;
    const std::vector<pixie::Entity> entities = PartEntities(world, pieces, copy.pieces, copy.wires);
    const std::string meta = std::format(R"({{"kind": "copy", "pieces": {}, "wires": {}}})", copy.pieces, copy.wires);
    copy.text = pixie::WriteEntities(world, types, entities, meta);
    auto fragment = nlohmann::json::parse(copy.text);
    std::set<std::string> ids;
    for (const auto& entity : fragment["entities"]) ids.insert(entity["id"].get<std::string>());
    for (auto& entity : fragment["entities"]) {
        auto& components = entity["components"];
        if (components.contains("Inside") && !ids.contains(components["Inside"]["chip"].get<std::string>())) components.erase("Inside");
    }
    copy.text = fragment.dump();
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
        moved = SnapToCircuitGrid(*at) - SnapToCircuitGrid(middle);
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
    return folder.empty() ? folder : folder / "templates-v2";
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

SaveReport TurnInTemplate(pixie::World& world, pixie::Entity piece, bool turn, const std::filesystem::path& folder) {
    const auto* inside = piece.TryGet<Inside>();
    const auto* chip = inside != nullptr && world.Registry().valid(inside->chip) ? world.Registry().try_get<Chip>(inside->chip) : nullptr;
    if (chip == nullptr || !piece.Has<Piece>()) {
        return {false, "Only a piece inside a chip turns in a template."};
    }
    const std::filesystem::path path = folder / (pixie::UserDataFolderName(chip->name) + ".json");
    const std::optional<std::string> text = ReadText(path);
    if (!text) {
        return {true, std::format("\"{}\" has no template here: turned in this circuit only.", chip->name)};
    }
    nlohmann::json file = nlohmann::json::parse(*text, nullptr, false);
    if (file.is_discarded() || !file.contains("entities") || !file["entities"].is_array()) {
        return {false, std::format("Could not read the template \"{}\".", chip->name)};
    }
    // The template's top pieces in its file, and the chip's in its content space: the same pieces, so
    // the difference of their means is the middle MakeChip took away.
    std::vector<nlohmann::json*> top;
    pxVec2 fileSum(0.0, 0.0);
    for (nlohmann::json& entity : file["entities"]) {
        const nlohmann::json& components = entity["components"];
        if (components.contains("Piece") && components.contains("Transform2D") && !components.contains("Inside")) {
            top.push_back(&entity);
            fileSum = fileSum + pxVec2(components["Transform2D"]["position"][0].get<double>(), components["Transform2D"]["position"][1].get<double>());
        }
    }
    pxVec2 chipSum(0.0, 0.0);
    std::size_t count = 0;
    for (const auto [id, other, p] : world.Registry().view<const Inside, const Piece>().each()) {
        if (other.chip == inside->chip) {
            chipSum = chipSum + pxVec2(other.position.x, other.position.y);
            ++count;
        }
    }
    if (top.empty() || count != top.size()) {
        return {false, std::format("The template \"{}\" no longer matches its chip: not turned there.", chip->name)};
    }
    const double n = static_cast<double>(count);
    const pxPoint place(inside->position.x + (fileSum.x - chipSum.x) / n, inside->position.y + (fileSum.y - chipSum.y) / n);
    const std::string kind = PieceKindNames()[static_cast<std::size_t>(piece.Get<Piece>().kind)];
    for (nlohmann::json* entity : top) {
        nlohmann::json& transform = (*entity)["components"]["Transform2D"];
        const double x = transform["position"][0].get<double>();
        const double y = transform["position"][1].get<double>();
        if ((*entity)["components"]["Piece"]["kind"] != kind || std::abs(x - place.x) > 1e-3 || std::abs(y - place.y) > 1e-3) {
            continue;
        }
        if (turn) {
            transform["rotation"] = std::remainder(transform["rotation"].get<double>() + std::numbers::pi / 2.0, 2.0 * std::numbers::pi);
        } else {
            transform["scale"][0] = -transform["scale"][0].get<double>();
        }
        const pixie::SceneReport report = pixie::SaveTextFile(file.dump(2), path);
        if (!report.ok) {
            return {false, "Could not save the template: " + report.error};
        }
        return {true, std::format("Turned in \"{}\": in every one, and in its template.", chip->name)};
    }
    return {false, std::format("The piece is not in the template \"{}\": turned in this circuit only.", chip->name)};
}

std::optional<std::string> ReadMetaText(const std::filesystem::path& file) {
    // The engine writes {"format", "version", "meta": {...}, "entities": [...]}: the meta is in the
    // first few kilobytes, however large the entities.
    constexpr std::size_t kHead = 64 * 1024;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::string head(kHead, '\0');
    in.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(in.gcount()));
    const std::size_t key = head.find("\"meta\"");
    if (key == std::string::npos) {
        return std::nullopt;
    }
    std::size_t open = key + 6;
    while (open < head.size() && (head[open] == ' ' || head[open] == ':' || head[open] == '\n' || head[open] == '\r' || head[open] == '\t')) {
        ++open;
    }
    if (open >= head.size() || head[open] != '{') {
        return std::nullopt;
    }
    // To the brace that closes it, past any in its strings.
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    for (std::size_t i = open; i < head.size(); ++i) {
        const char c = head[i];
        if (inString) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inString = false;
            }
            continue;
        }
        if (c == '"') {
            inString = true;
        } else if (c == '{') {
            ++depth;
        } else if (c == '}' && --depth == 0) {
            return head.substr(open, i - open + 1);
        }
    }
    return std::nullopt;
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
        // The meta at the file's head, or else from the whole file.
        std::optional<nlohmann::json> meta;
        if (const std::optional<std::string> head = ReadMetaText(entry.path())) {
            if (nlohmann::json fields = nlohmann::json::parse(*head, nullptr, false); fields.is_object()) {
                meta = std::move(fields);
            }
        }
        if (!meta) {
            const std::optional<std::string> text = ReadText(entry.path());
            meta = text ? MetaOf(*text) : std::nullopt;
        }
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
    const auto document = nlohmann::json::parse(*text, nullptr, false);
    const bool bundle = document.is_object() && document.value("format", std::string()) == "logic-circuit-bundle";
    const auto rootMeta = bundle ? std::optional<nlohmann::json>(document["meta"]) : meta;
    if (rootMeta && rootMeta->value("kind", std::string()) == "circuit") {
        // A library chip is stored once, as references to its dependencies. Resolve those references
        // before wrapping its top-level contents; reading it as a flat template would leave empty chips.
        if (rootMeta->value("whole", false)) return {};
        const SaveInfo save{file, rootMeta->value("name", file.stem().string()), file.parent_path().filename().string(), bundle};
        std::vector<pixie::Entity> contents;
        if (!LoadFromLibrary(world, types, save, at, contents).ok || contents.empty()) return {};
        for (const auto entity : contents) if (entity.Has<Piece>()) UpdateLook(entity, false);
        const auto chip = MakeChip(world, contents, save.name, SnapToCircuitGrid(at), true, rootMeta->value("preserveOrigin", false));
        chip.Get<Chip>().device = rootMeta->value("device", chip.Get<Chip>().device);
        chip.Get<Chip>().board = rootMeta->value("board", false);
        if (rootMeta->contains("chipBox")) {
            const auto& box = (*rootMeta)["chipBox"];
            ResizeChip(world, chip, box.value("width", chip.Get<Piece>().width), box.value("height", chip.Get<Piece>().height));
            if (chip.Get<Chip>().board) {
                chip.Get<Piece>().width = box.value("width", chip.Get<Piece>().width);
                chip.Get<Piece>().height = box.value("height", chip.Get<Piece>().height);
            }
            const auto positions = [](const nlohmann::json& source) {
                std::vector<pxPoint> result;
                if (source.is_array()) for (const auto& p : source) if (p.is_array() && p.size() == 2) result.emplace_back(p[0].get<double>(), p[1].get<double>());
                return result;
            };
            chip.Get<Piece>().inputPositions = positions(box.value("inputPositions", nlohmann::json::array()));
            chip.Get<Piece>().outputPositions = positions(box.value("outputPositions", nlohmann::json::array()));
            chip.Get<Chip>().contentScale = rootMeta->value("contentScale", chip.Get<Chip>().contentScale);
            if (rootMeta->contains("contentCenter")) {
                const auto& center = (*rootMeta)["contentCenter"];
                if (center.is_array() && center.size() == 2) chip.Get<Chip>().contentCenter = {center[0].get<double>(), center[1].get<double>()};
            }
            chip.Get<Chip>().placed = false;
            PlaceContents(world, nullptr);
        }
        if (chip.Get<Chip>().board) RevealCircuitBoard(world,chip,false);
        chip.Get<Chip>().documentPath = bundle ? file.string() : std::string();
        return {chip};
    }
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
    return {MakeChip(world, report.entities, name, SnapToCircuitGrid(at))};
}
