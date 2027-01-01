#include "GateShapes.hpp"

#include "GatesJson.hpp"

#include "pixie/core/Log.hpp"

#include <nlohmann/json.hpp>

#include <format>
#include <map>
#include <string>

namespace {

pxPoint ReadPoint(const nlohmann::json& value) {
    return pxPoint(value.at(0).get<double>(), value.at(1).get<double>());
}

std::map<std::string, GateShape, std::less<>> ReadShapes() {
    std::map<std::string, GateShape, std::less<>> shapes;
    try {
        const nlohmann::json document = nlohmann::json::parse(kGatesJson);
        for (const auto& [name, sprite] : document.at("sprites").items()) {
            GateShape shape;
            for (const nlohmann::json& side : sprite.at("sides")) {
                const int index = side.at(0).get<int>();
                if (index < 0 || index > 3) {
                    continue;
                }
                const nlohmann::json& sets = side.at(1);
                if (sets.empty()) {
                    shape.outputSide = index;
                    continue;
                }
                for (const nlohmann::json& set : sets) {
                    std::vector<pxPoint> anchors;
                    for (const nlohmann::json& point : set) {
                        anchors.push_back(ReadPoint(point));
                    }
                    shape.inputs[static_cast<std::size_t>(index)].push_back(std::move(anchors));
                }
            }
            if (sprite.contains("output") && !sprite.at("output").is_null()) {
                shape.output = ReadPoint(sprite.at("output"));
            }
            const nlohmann::json& body = sprite.at("body");
            shape.body = pxRect(body.at(0).get<double>(), body.at(1).get<double>(), body.at(2).get<double>(),
                                body.at(3).get<double>());
            shapes.emplace(name, std::move(shape));
        }
    } catch (const nlohmann::json::exception& e) {
        pixie::LogError(std::format("gates.json cannot be read: {}", e.what()));
    }
    return shapes;
}

} // namespace

std::span<const pxPoint> GateShape::Inputs(int side, int count) const {
    if (side < 0 || side > 3 || count < 1) {
        return {};
    }
    const auto& sets = inputs[static_cast<std::size_t>(side)];
    if (static_cast<std::size_t>(count) > sets.size()) {
        return {};
    }
    return sets[static_cast<std::size_t>(count - 1)];
}

const GateShape* FindGateShape(std::string_view name) {
    static const auto shapes = ReadShapes();
    const auto found = shapes.find(name);
    return found == shapes.end() ? nullptr : &found->second;
}

pxPoint SideNormal(int side) {
    switch (side) {
    case GateShape::kTop:
        return pxPoint(0.0, -1.0);
    case GateShape::kLeft:
        return pxPoint(-1.0, 0.0);
    case GateShape::kBottom:
        return pxPoint(0.0, 1.0);
    default:
        return pxPoint(1.0, 0.0);
    }
}
