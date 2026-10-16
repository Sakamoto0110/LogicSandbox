#include "Saves.hpp"

#include "Pieces.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/UserData.hpp"
#include "pixie/runtime/World.hpp"

#include <nlohmann/json.hpp>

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
