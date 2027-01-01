// Build an importable bench from the editor's own circuit and serialization code.
// logic-cpu8 <new output directory> [program.asm]
#include "Rig.hpp"
#include "Chips.hpp"
#include "Cpu8Rom.hpp"
#include "Library.hpp"
#include "Saves.hpp"

#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <format>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using E = pixie::Entity;
using K = PieceKind;

void BuildBoard(Rig& rig, std::string_view text) {
    const auto program = cpu8::Assemble(text);
    if (!program) throw std::runtime_error(std::format("Line {}: {}", program.errorLine + 1, program.error));
    auto& world = rig.world;
    auto placed = PlaceTemplate(world, rig.types, CatalogFolder() / "chips/pipeline cpu 8.json", {140, 0});
    if (placed.size() != 1) throw std::runtime_error("Run tools/catalog.py to build the processor first.");
    auto cpu = placed.front();
    ResizeChip(world, cpu, 380, 952);
    const auto rom = cpu8::BuildRom(world, program, text, {-370, -138});
    auto& positions = cpu.Get<Piece>().inputPositions;
    for (int i = 0; i < 24; ++i) positions.push_back({-1, (-414.0+24*i)/476.0});
    for (int y : {208,240,272,304,336,368,396,458}) positions.push_back({-1, y/476.0});
    for (int i = 0; i < 31; ++i) {
        const double y = i < 8 ? -360 + i*24 : (i-8)*27 - 154;
        cpu.Get<Piece>().outputPositions.push_back({1,y/476});
    }
    const auto pins = PortsOf(world, cpu);
    const auto memory = PortsOf(world, rom);
    if (pins.inputs.size() != 32 || pins.outputs.size() != 31 || memory.inputs.size() != 8 ||
        memory.outputs.size() != 24) throw std::runtime_error("Unexpected CPU or ROM pin count.");
    const auto pack = CreatePiece(world, K::Pack, {538, -276});
    const auto unpack = CreatePiece(world, K::Unpack, {-668, -138});
    pack.Get<Piece>().inputs = unpack.Get<Piece>().inputs = 8;
    for (int i = 0; i < 8; ++i) {
        CreateWire(world, cpu, pack, i, {}, i);
        CreateWire(world, unpack, rom, i, {}, i);
    }
    CreateWire(world, pack, unpack, 0, {{716,-276},{716,-548},{-774,-548},{-774,-138}});
    for (int i = 0; i < 24; ++i) {
        if (memory.outputs[i].Get<Piece>().label != pins.inputs[i].Get<Piece>().label)
            throw std::runtime_error("Program and control words must line up with the CPU inputs.");
        CreateWire(world, rom, cpu, i, {}, i);
    }
    const auto shape = GeometryOf(cpu);
    for (int i = 0; i < 8; ++i) {
        const auto& label = pins.inputs[i+24].Get<Piece>().label;
        const bool button = label == "CLK" || label == "CLR";
        const double x = i < 4 ? -540 : i < 6 ? -384 : i == 6 ? -190 : -522;
        const double y = shape->inputs[i+24].end.y;
        auto lead = CreatePiece(world, button ? K::Button : K::In, {x, y});
        lead.Get<Piece>().label = label;
        if (!button) lead.Get<Piece>().on = label == "IE";
        CreateWire(world, lead, cpu, i+24, {});
    }
    for (int i = 8; i < 31; ++i) {
        const double y = (i-8)*27 - 154;
        auto lead = CreatePiece(world, K::Out, {632, y});
        lead.Get<Piece>().label = pins.outputs[i].Get<Piece>().label;
        CreateWire(world, cpu, lead, 0, {}, i);
    }
}

// The editor gives every entity a fresh scene ID. Use stable document-local IDs for
// the checked-in example, keeping all references within the document that owns them.
void WriteBundle(const fs::path& path, const fs::path& out) {
    using Json = nlohmann::json;
    std::ifstream file(path);
    auto data = Json::parse(file);
    std::uint64_t id = 0;
    std::ofstream dest(out, std::ios::binary);
    dest << R"({"format":"logic-circuit-bundle","version":1,"meta":)" << data.at("meta").dump()
         << R"(,"root":)" << data.at("root").dump() << ",\"circuits\":{\n";
    bool first = true;
    for (auto& [name, doc] : data.at("circuits").items()) {
        auto entities = std::move(doc.at("entities"));
        doc.erase("entities");
        std::map<std::string, std::string> ids;
        for (auto& e : entities) {
            const auto key = std::format("{:016x}", ++id);
            ids.emplace(e.at("id").get<std::string>(), key);
            e.at("id") = key;
        }
        auto header = doc.dump();
        header.pop_back();
        dest << (first ? "" : ",\n") << Json(name).dump() << ":" << header << ",\"entities\":[\n";
        first = false;
        bool next = false;
        for (auto& e : entities) {
            auto& components = e.at("components");
            if (components.contains("Wire")) {
                auto& wire = components.at("Wire");
                for (const auto* key : {"from","to"}) wire.at(key) = ids.at(wire.at(key).get<std::string>());
            }
            if (next) dest << ",\n";
            next = true;
            dest << e.dump();
        }
        dest << "]}";
    }
    std::ifstream license(CatalogFolder().parent_path() / "LICENSE");
    if (!license) throw std::runtime_error("The project license is missing.");
    std::ostringstream notice;
    notice << license.rdbuf();
    dest << "},\"license\":" << Json(notice.str()).dump() << "}\n";
    dest.close();
    if (!dest) throw std::runtime_error("Failed to write the portable board.");
}
}

int main(int argc, char** argv) try {
    if (argc != 2 && argc != 3) throw std::runtime_error("Usage: logic-cpu8 <new directory> [program.asm]");
    const fs::path out(argv[1]);
    std::string source(cpu8::InterruptProgram);
    if (argc == 3) {
        std::ifstream stream(argv[2]);
        if (!stream) throw std::runtime_error("Could not read the source file.");
        std::ostringstream text;
        text << stream.rdbuf();
        source = text.str();
    }
    Rig rig;
    BuildBoard(rig, source);
    if (!fs::create_directories(out)) throw std::runtime_error("Choose a new output directory.");
    const auto report = SaveToLibrary(rig.world, rig.types, {}, cpu8::Example, out / "library");
    if (!report.ok) throw std::runtime_error(report.message);
    WriteBundle(out / "library/bundles/8-bit cpu.json", out / "cpu8.json");
    std::cout << "Wrote " << out / "cpu8.json" << '\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
