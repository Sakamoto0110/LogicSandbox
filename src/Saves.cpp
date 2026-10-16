#include "Saves.hpp"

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
    std::string text;
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) {
            return {false, "Could not load the circuit: its file cannot be opened."};
        }
        std::ostringstream read;
        read << file.rdbuf();
        text = std::move(read).str();
    }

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
    std::vector<pixie::Entity> entities;
    const auto copied = [&](entt::entity id) {
        return std::any_of(pieces.begin(), pieces.end(), [&](pixie::Entity p) { return p.Id() == id; });
    };
    for (const pixie::Entity piece : pieces) {
        if (piece.IsAlive() && piece.TryGet<Piece>() != nullptr) {
            entities.push_back(piece);
            ++copy.pieces;
        }
    }
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (copied(wire.from) && copied(wire.to)) {
            entities.push_back(entity);
            ++copy.wires;
        }
    });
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
    std::vector<pixie::Entity> pieces;
    pxVec2 sum(0.0, 0.0);
    for (const pixie::Entity entity : report.entities) {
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
    for (pixie::Entity entity : report.entities) {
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
    return report.entities;
}
