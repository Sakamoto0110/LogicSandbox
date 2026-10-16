#include "Chips.hpp"

#include "Pieces.hpp"
#include "Wires.hpp"

#include "pixie/Camera2D.hpp"
#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Shape.hpp"
#include "pixie/runtime/Sprite.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

namespace {

// How wide a wire is drawn at full size, in world units; inside a chip, times the content's scale.
constexpr double kWireWidth = 3.0;

double ScaleSize(const pixie::Transform2D& transform) {
    return std::abs(transform.scale.x);
}

// Shows or hides what the engine draws of an inner entity.
void Show(pixie::Entity entity, bool shown) {
    if (auto* sprite = entity.TryGet<pixie::Sprite>()) {
        sprite->visible = shown;
    }
    if (auto* shape = entity.TryGet<pixie::Shape>()) {
        shape->visible = shown;
    }
    if (auto* path = entity.TryGet<pixie::Path>()) {
        path->visible = shown;
    }
}

// The direct content of every chip, by chip.
std::unordered_map<entt::entity, std::vector<entt::entity>> Children(pixie::World& world) {
    std::unordered_map<entt::entity, std::vector<entt::entity>> children;
    for (const auto [id, inside] : world.Registry().view<const Inside>().each()) {
        children[inside.chip].push_back(id);
    }
    return children;
}

// Places `chip`'s content after it, and on down; `shown`: whether the chip itself is on screen.
void Place(pixie::World& world, const std::unordered_map<entt::entity, std::vector<entt::entity>>& children, pixie::Entity chip,
           bool shown, const pixie::Camera2D* camera) {
    const auto found = children.find(chip.Id());
    if (found == children.end()) {
        return;
    }
    const pixie::Transform2D content = ContentTransform(chip);
    const bool open = shown && camera != nullptr && ChipOpen(chip, camera->Zoom());
    for (const entt::entity id : found->second) {
        pixie::Entity entity = world.Wrap(id);
        auto& inside = entity.Get<Inside>();
        inside.shown = open;
        auto* transform = entity.TryGet<pixie::Transform2D>();
        if (transform == nullptr) {
            continue;
        }
        if (entity.Has<Wire>()) {
            *transform = content;
            if (auto* path = entity.TryGet<pixie::Path>()) {
                path->width = kWireWidth * ScaleSize(content);
            }
        } else {
            *transform = Compose(content, LocalTransform(inside));
        }
        world.ResetInterpolation(entity);
        Show(entity, open);
        if (const auto* piece = entity.TryGet<Piece>(); piece != nullptr && piece->kind == PieceKind::Chip) {
            Place(world, children, entity, open, camera);
        }
    }
}

} // namespace

void DescribeChips(pixie::ComponentTypes& types) {
    types.Add<Inside>("Inside")
        .Field<&Inside::chip>("chip")
        .References("Piece")
        .Tooltip("The chip this piece or wire lies in.")
        .Field<&Inside::port>("port")
        .Tooltip("For a port, its pin on the chip from 0 at the top; -1 for the rest.")
        .Range(-1.0, 63.0, 1.0)
        .Field<&Inside::position>("position")
        .Tooltip("Where it lies in the chip's content space: the template's coordinates, its middle at 0, 0.")
        .Field<&Inside::rotation>("rotation")
        .Tooltip("How it is turned in the chip's content space, in radians.")
        .Field<&Inside::scale>("scale")
        .Tooltip("Its scale in the chip's content space; a negative X mirrors it.");
    types.Add<Chip>("Chip")
        .Field<&Chip::name>("name")
        .Tooltip("The template the chip was placed from.")
        .Field<&Chip::contentScale>("contentScale")
        .Label("content scale")
        .Tooltip("The scale its content is drawn at, so that it fits the box.")
        .Range(0.001, 1.0);
}

pixie::Transform2D Compose(const pixie::Transform2D& outer, const pixie::Transform2D& inner) {
    const double x = inner.position.x * outer.scale.x;
    const double y = inner.position.y * outer.scale.y;
    const double c = std::cos(outer.rotation);
    const double s = std::sin(outer.rotation);
    pixie::Transform2D result;
    result.position = pxPoint(outer.position.x + c * x - s * y, outer.position.y + s * x + c * y);
    // A mirrored outer space turns its content the other way.
    const double sign = outer.scale.x * outer.scale.y < 0.0 ? -1.0 : 1.0;
    result.rotation = std::remainder(outer.rotation + sign * inner.rotation, 2.0 * 3.14159265358979323846);
    result.scale = pxVec2(outer.scale.x * inner.scale.x, outer.scale.y * inner.scale.y);
    return result;
}

pixie::Transform2D LocalTransform(const Inside& inside) {
    return pixie::Transform2D{inside.position, inside.rotation, inside.scale};
}

pixie::Transform2D ContentTransform(pixie::Entity chip) {
    const double scale = chip.Has<Chip>() ? chip.Get<Chip>().contentScale : 1.0;
    return Compose(chip.Get<pixie::Transform2D>(), pixie::Transform2D{pxPoint(0.0, 0.0), 0.0, pxVec2(scale, scale)});
}

entt::entity ChipOf(pixie::World& world, entt::entity entity) {
    if (!world.Registry().valid(entity)) {
        return entt::null;
    }
    const auto* inside = world.Registry().try_get<Inside>(entity);
    return inside != nullptr ? inside->chip : entt::null;
}

bool IsInside(pixie::World& world, entt::entity entity) {
    return world.Registry().valid(entity) && world.Registry().all_of<Inside>(entity);
}

bool ChipOpen(pixie::Entity chip, double zoom) {
    const auto* piece = chip.TryGet<Piece>();
    const auto* transform = chip.TryGet<pixie::Transform2D>();
    if (piece == nullptr || transform == nullptr || piece->kind != PieceKind::Chip) {
        return false;
    }
    const double size = std::abs(transform->scale.y) * zoom;
    const double content = chip.Has<Chip>() ? chip.Get<Chip>().contentScale : 1.0;
    return 2.0 * BoxHalfSize(*piece).y * size >= kChipOpenPixels && content * size >= kChipOpenContentScale;
}

ChipPorts PortsOf(pixie::World& world, pixie::Entity chip) {
    ChipPorts ports;
    for (const auto [id, inside, piece] : world.Registry().view<const Inside, const Piece>().each()) {
        if (inside.chip != chip.Id() || inside.port < 0) {
            continue;
        }
        auto& list = IsInputPort(piece.kind) ? ports.inputs : ports.outputs;
        if (!IsInputPort(piece.kind) && !IsOutputPort(piece.kind)) {
            continue;
        }
        const auto at = static_cast<std::size_t>(inside.port);
        if (list.size() <= at) {
            list.resize(at + 1);
        }
        list[at] = world.Wrap(id);
    }
    return ports;
}

std::vector<pixie::Entity> ContentsOf(pixie::World& world, pixie::Entity chip) {
    const auto children = Children(world);
    std::vector<pixie::Entity> contents;
    std::vector<entt::entity> frontier = {chip.Id()};
    while (!frontier.empty()) {
        const entt::entity next = frontier.back();
        frontier.pop_back();
        const auto found = children.find(next);
        if (found == children.end()) {
            continue;
        }
        for (const entt::entity id : found->second) {
            contents.push_back(world.Wrap(id));
            frontier.push_back(id);
        }
    }
    return contents;
}

std::vector<pixie::Entity> WithContents(pixie::World& world, std::span<const pixie::Entity> entities) {
    std::vector<pixie::Entity> all;
    std::set<entt::entity> seen;
    const auto add = [&](pixie::Entity entity) {
        if (entity.IsAlive() && seen.insert(entity.Id()).second) {
            all.push_back(entity);
        }
    };
    for (const pixie::Entity entity : entities) {
        add(entity);
        if (const auto* piece = entity.TryGet<Piece>(); piece != nullptr && piece->kind == PieceKind::Chip) {
            for (const pixie::Entity inner : ContentsOf(world, entity)) {
                add(inner);
            }
        }
    }
    return all;
}

pixie::Entity MakeChip(pixie::World& world, std::span<const pixie::Entity> entities, std::string name, pxPoint at) {
    std::set<entt::entity> set;
    for (const pixie::Entity entity : entities) {
        set.insert(entity.Id());
    }
    // The template's own level: what is not inside a chip of the set.
    std::vector<pixie::Entity> top;
    for (const pixie::Entity entity : entities) {
        const auto* inside = entity.TryGet<Inside>();
        if (inside == nullptr || !set.contains(inside->chip)) {
            top.push_back(entity);
        }
    }
    pxVec2 sum(0.0, 0.0);
    int count = 0;
    for (const pixie::Entity entity : top) {
        if (entity.Has<Piece>() && entity.Has<pixie::Transform2D>()) {
            sum += entity.Get<pixie::Transform2D>().position - pxPoint(0.0, 0.0);
            ++count;
        }
    }
    const pxVec2 middle = count > 0 ? sum / static_cast<double>(count) : pxVec2(0.0, 0.0);

    pixie::Entity chip = world.Create(name);
    chip.Add<pixie::Transform2D>(pixie::Transform2D{at, 0.0, pxVec2(1.0, 1.0)});
    Piece& box = chip.Add<Piece>();
    box.kind = PieceKind::Chip;
    box.label = name;
    chip.Add<Chip>(Chip{name, 1.0});
    chip.Add<PieceState>();
    pixie::AddToScene(chip);

    std::vector<pixie::Entity> inputs;
    std::vector<pixie::Entity> outputs;
    double left = 0.0;
    double right = 0.0;
    double up = 0.0;
    double down = 0.0;
    for (pixie::Entity entity : top) {
        if (auto* wire = entity.TryGet<Wire>()) {
            for (pxPoint& bend : wire->bends) {
                bend = bend - middle;
            }
            entity.Add<Inside>(Inside{chip.Id(), -1, pxPoint(0.0, 0.0), 0.0, pxVec2(1.0, 1.0)});
            continue;
        }
        const auto* piece = entity.TryGet<Piece>();
        if (piece == nullptr || !entity.Has<pixie::Transform2D>()) {
            continue;
        }
        const pixie::Transform2D t = entity.Get<pixie::Transform2D>();
        const pxPoint local = t.position - middle;
        entity.Add<Inside>(Inside{chip.Id(), -1, local, t.rotation, t.scale});
        left = std::min(left, local.x);
        right = std::max(right, local.x);
        up = std::min(up, local.y);
        down = std::max(down, local.y);
        if (IsInputPort(piece->kind)) {
            inputs.push_back(entity);
        } else if (IsOutputPort(piece->kind)) {
            outputs.push_back(entity);
        }
    }
    // Pins top to bottom, then left to right.
    const auto byPlace = [](pixie::Entity a, pixie::Entity b) {
        const pxPoint pa = a.Get<Inside>().position;
        const pxPoint pb = b.Get<Inside>().position;
        return pa.y != pb.y ? pa.y < pb.y : pa.x < pb.x;
    };
    std::sort(inputs.begin(), inputs.end(), byPlace);
    std::sort(outputs.begin(), outputs.end(), byPlace);
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        inputs[i].Get<Inside>().port = static_cast<int>(i);
    }
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        outputs[i].Get<Inside>().port = static_cast<int>(i);
    }
    box.inputs = static_cast<int>(inputs.size());
    box.outputs = static_cast<int>(outputs.size());

    // The content, with a margin for the pieces' size, fits the box with room for the pins' labels.
    constexpr double kMargin = 48.0;
    const pxVec2 half = BoxHalfSize(box);
    const double width = right - left + 2.0 * kMargin;
    const double height = down - up + 2.0 * kMargin;
    chip.Get<Chip>().contentScale = std::min({(2.0 * half.x - 24.0) / width, (2.0 * half.y - 12.0) / height, 1.0});

    for (pixie::Entity entity : top) {
        if (entity.Has<Wire>()) {
            RouteAgain(world, entity);
        }
        if (auto* state = entity.TryGet<PieceState>()) {
            state->dirty = true;
        }
    }
    PlaceContents(world, nullptr);
    return chip;
}

void PlaceContents(pixie::World& world, const pixie::Camera2D* camera) {
    const auto children = Children(world);
    std::vector<pixie::Entity> roots;
    for (const auto [id, piece] : world.Registry().view<const Piece>().each()) {
        if (piece.kind == PieceKind::Chip && !world.Registry().all_of<Inside>(id)) {
            roots.push_back(world.Wrap(id));
        }
    }
    for (const pixie::Entity chip : roots) {
        Place(world, children, chip, true, camera);
    }
}

std::vector<pixie::Entity> ExplodeChip(pixie::World& world, pixie::Entity chip) {
    const ChipPorts ports = PortsOf(world, chip);
    std::vector<pixie::Entity> children;
    for (const auto [id, inside] : world.Registry().view<const Inside>().each()) {
        if (inside.chip == chip.Id()) {
            children.push_back(world.Wrap(id));
        }
    }
    // Out at full size, around the chip's place.
    const pixie::Transform2D& chipTransform = chip.Get<pixie::Transform2D>();
    const pixie::Transform2D around{chipTransform.position, chipTransform.rotation,
                                    pxVec2(chipTransform.scale.x < 0.0 ? -1.0 : 1.0, 1.0)};
    std::vector<pixie::Entity> pieces;
    for (pixie::Entity entity : children) {
        const Inside inside = entity.Get<Inside>();
        entity.Remove<Inside>();
        Show(entity, true);
        if (auto* wire = entity.TryGet<Wire>()) {
            for (pxPoint& bend : wire->bends) {
                bend = Compose(around, pixie::Transform2D{bend, 0.0, pxVec2(1.0, 1.0)}).position;
            }
            entity.Get<pixie::Transform2D>() = pixie::Transform2D{};
            if (auto* path = entity.TryGet<pixie::Path>()) {
                path->width = kWireWidth;
            }
            world.ResetInterpolation(entity);
            continue;
        }
        entity.Get<pixie::Transform2D>() = Compose(around, LocalTransform(inside));
        world.ResetInterpolation(entity);
        if (entity.Has<Piece>()) {
            pieces.push_back(entity);
        }
    }

    // Ports that were sources or lamps become In and Out ports, so the outside wires hold.
    const auto asPort = [&](pixie::Entity port, PieceKind kind) {
        Piece& piece = port.Get<Piece>();
        if (piece.kind == kind) {
            return;
        }
        const bool on = piece.on;
        piece.kind = kind;
        piece.inputs = 1;
        piece.on = kind == PieceKind::In ? on : true;
        if (port.Has<pixie::Sprite>()) {
            port.Remove<pixie::Sprite>();
        }
        auto& transform = port.Get<pixie::Transform2D>();
        transform.scale = pxVec2(transform.scale.x < 0.0 ? -1.0 : 1.0, 1.0);
        world.ResetInterpolation(port);
    };
    std::vector<pixie::Entity> outside;
    world.Each<Wire>([&](pixie::Entity entity, Wire& wire) {
        if (wire.to == chip.Id() && wire.toPin >= 0 && static_cast<std::size_t>(wire.toPin) < ports.inputs.size()) {
            pixie::Entity port = ports.inputs[static_cast<std::size_t>(wire.toPin)];
            asPort(port, PieceKind::In);
            wire.to = port.Id();
            wire.toPin = 0;
            outside.push_back(entity);
        }
        if (wire.from == chip.Id() && wire.fromPin >= 0 && static_cast<std::size_t>(wire.fromPin) < ports.outputs.size()) {
            pixie::Entity port = ports.outputs[static_cast<std::size_t>(wire.fromPin)];
            asPort(port, PieceKind::Out);
            wire.from = port.Id();
            wire.fromPin = 0;
            outside.push_back(entity);
        }
    });
    chip.Destroy();
    for (pixie::Entity entity : children) {
        if (entity.Has<Wire>()) {
            RouteAgain(world, entity);
        }
        if (auto* state = entity.TryGet<PieceState>()) {
            state->dirty = true;
        }
    }
    for (pixie::Entity wire : outside) {
        RouteAgain(world, wire);
    }
    return pieces;
}

void DestroyChip(pixie::World& world, pixie::Entity chip) {
    for (pixie::Entity entity : ContentsOf(world, chip)) {
        entity.Destroy();
    }
    chip.Destroy();
}
