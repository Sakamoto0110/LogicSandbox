#include "Chips.hpp"
#include "CircuitBoard.hpp"

#include "Pieces.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/render/2d/Camera2D.hpp"
#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Shape.hpp"
#include "pixie/runtime/Sprite.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <map>
#include <unordered_map>

namespace {

// How wide a wire is drawn at full size, in world units, a bus wider; inside a chip, times the
// content's scale.
double WireWidth(pixie::World& world, const Wire& wire) {
    return WireLanes(world, wire) > 1 ? 7.0 : 3.0;
}

double ScaleSize(const pixie::Transform2D& transform) {
    return std::abs(transform.scale.x);
}

// Shows or hides what the engine draws of an inner entity.
void Show(pixie::Entity entity, bool shown) {
    if (entity.Has<Inside>()) {
        if (shown) entity.GetWorld().Registry().get_or_emplace<PresentedInside>(entity.Id());
        else entity.GetWorld().Registry().remove<PresentedInside>(entity.Id());
    }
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

// The inside view's chip, kept with the World, and the one last placed so.
struct View {
    entt::entity chip = entt::null;
    entt::entity placed = entt::null;
};

View& ViewOf(pixie::World& world) {
    entt::registry& registry = world.Registry();
    if (auto* view = registry.ctx().find<View>()) {
        return *view;
    }
    return registry.ctx().emplace<View>();
}

// Where `chip`'s content lies in the World: at full size around 0, 0 while viewed, else in its box.
pixie::Transform2D PlacedContent(pixie::Entity chip, bool viewed) {
    return viewed ? pixie::Transform2D{pxPoint(0.0, 0.0), 0.0, pxVec2(1.0, 1.0)} : ContentTransform(chip);
}

// Whether `chip`'s content shows: it is viewed, or revealed and shown itself.
bool Opens(pixie::Entity chip, bool shown, entt::entity viewed) {
    const auto* box = chip.TryGet<Chip>();
    return chip.Id() == viewed || (shown && box != nullptr && box->revealed);
}

// Whether `chip` shows its face: a device shown, neither viewed nor revealed (its gear shows its
// circuit in its box instead).
bool ShowsFace(pixie::Entity chip, bool shown, entt::entity viewed) {
    const auto* box = chip.TryGet<Chip>();
    return box != nullptr && box->device && !box->board && !box->revealed && shown && chip.Id() != viewed;
}

// Whether nothing `chip`'s content depends on changed since it was last placed: its content is where
// it was, shown or hidden as it was, and so is the content of the chips in it.
bool PlacedAsIs(pixie::Entity chip, bool shown, entt::entity viewed) {
    const auto* box = chip.TryGet<Chip>();
    if (box == nullptr || !box->placed || box->placedFace != ShowsFace(chip, shown, viewed)) {
        return false;
    }
    const bool open = Opens(chip, shown, viewed);
    const pixie::Transform2D content = PlacedContent(chip, chip.Id() == viewed);
    return box->placedOpen == open && box->placedContent.position.x == content.position.x &&
           box->placedContent.position.y == content.position.y && box->placedContent.rotation == content.rotation &&
           box->placedContent.scale.x == content.scale.x && box->placedContent.scale.y == content.scale.y;
}

// Places `chip`'s content after it, and on down; `shown`: whether the chip itself shows.
void Place(pixie::World& world, const std::unordered_map<entt::entity, std::vector<entt::entity>>& children, pixie::Entity chip,
           bool shown, entt::entity viewed) {
    const auto found = children.find(chip.Id());
    if (found == children.end()) {
        return;
    }
    const bool open = Opens(chip, shown, viewed);
    const bool face = ShowsFace(chip, shown, viewed);
    const pixie::Transform2D content = PlacedContent(chip, chip.Id() == viewed);
    if (PlacedAsIs(chip, shown, viewed)) {
        return;
    }
    if (auto* box = chip.TryGet<Chip>()) {
        box->placed = true;
        box->placedOpen = open;
        box->placedFace = face;
        box->placedContent = content;
    }
    for (const entt::entity id : found->second) {
        pixie::Entity entity = world.Wrap(id);
        auto& inside = entity.Get<Inside>();
        // On a device's face: upright at full size where the face has it, shown; the rest hidden.
        inside.onFace = face && inside.face;
        const bool frontOnly = shown && chip.Get<Chip>().board && !open;
        inside.shown = frontOnly ? IsBoardControl(entity) : face ? inside.face : open;
        if (frontOnly && entity.Has<Wire>()) {
            const auto& wire = entity.Get<Wire>();
            inside.shown = IsBoardControl(world.Wrap(wire.from)) && IsBoardControl(world.Wrap(wire.to));
        }
        auto* transform = entity.TryGet<pixie::Transform2D>();
        if (transform == nullptr) {
            continue;
        }
        if (inside.onFace) {
            const pxVec2 size(std::abs(inside.scale.x) * inside.faceScale, std::abs(inside.scale.y) * inside.faceScale);
            *transform = Compose(chip.Get<pixie::Transform2D>(), pixie::Transform2D{inside.facePosition, 0.0, size});
            world.ResetInterpolation(entity);
            Show(entity, true);
            continue;
        }
        if (entity.Has<Wire>()) {
            *transform = content;
            RouteAgain(world, entity);
            if (auto* path = entity.TryGet<pixie::Path>()) {
                path->width = WireWidth(world, entity.Get<Wire>()) * ScaleSize(content);
            }
        } else {
            *transform = Compose(content, ChipLocalTransform(entity));
        }
        world.ResetInterpolation(entity);
        Show(entity, inside.shown);
        if (const auto* piece = entity.TryGet<Piece>(); piece != nullptr && piece->kind == PieceKind::Chip) {
            Place(world, children, entity, inside.shown, viewed);
        }
    }
}

// Lays out a device's face: on top its keypads and pinpads side by side, centered over the displays,
// each as wide as a third of the widest display (kFaceKeysShare), and its buttons and switches in a
// column beside them, each label under it; under them its displays stacked, right-justified on the
// widest, each label at its left. The displays in the order they lie in the template from top to
// bottom, then left to right, as a circuit folded in rows reads; the pads, buttons, and switches left
// to right, then top to bottom. Sets each one's facePosition from the face's top left, and its
// faceScale; returns the face's size.
pxVec2 LayoutFace(std::vector<pixie::Entity> faces) {
    constexpr double kGap = 24.0;
    constexpr double kLabels = 160.0;
    std::sort(faces.begin(), faces.end(), [](pixie::Entity a, pixie::Entity b) {
        const pxPoint pa = a.Get<Inside>().position;
        const pxPoint pb = b.Get<Inside>().position;
        return pa.x != pb.x ? pa.x < pb.x : pa.y < pb.y;
    });
    const auto isDisplay = [](PieceKind kind) {
        return kind == PieceKind::Display || kind == PieceKind::Display8 || kind == PieceKind::Probe;
    };
    // The displays top to bottom.
    std::vector<pixie::Entity> displays;
    for (const pixie::Entity face : faces) {
        if (isDisplay(face.Get<Piece>().kind)) {
            displays.push_back(face);
        }
    }
    std::sort(displays.begin(), displays.end(), [](pixie::Entity a, pixie::Entity b) {
        const pxPoint pa = a.Get<Inside>().position;
        const pxPoint pb = b.Get<Inside>().position;
        return pa.y != pb.y ? pa.y < pb.y : pa.x < pb.x;
    });
    const auto isPad = [](PieceKind kind) { return kind == PieceKind::Pinpad || kind == PieceKind::Keypad; };
    const auto isControl = [](PieceKind kind) { return kind == PieceKind::Button || kind == PieceKind::Power; };
    bool labelled = false;
    double widest = 0.0;
    for (pixie::Entity face : faces) {
        const Piece& piece = face.Get<Piece>();
        face.Get<Inside>().faceScale = FaceScale(piece.kind);
        if (isDisplay(piece.kind)) {
            labelled = labelled || !piece.label.empty();
            widest = std::max(widest, 2.0 * FaceHalfSize(piece).x * FaceScale(piece.kind));
        }
    }
    const double labels = labelled ? kLabels : 0.0;
    const auto halfOf = [](pixie::Entity face) { return FaceHalfSize(face.Get<Piece>()) * face.Get<Inside>().faceScale; };

    // The top row: the pads, a third of the widest display each, then the controls' column.
    double pads = 0.0;
    double padsTall = 0.0;
    for (pixie::Entity face : faces) {
        if (isPad(face.Get<Piece>().kind)) {
            if (widest > 0.0) {
                face.Get<Inside>().faceScale = kFaceKeysShare * widest / (2.0 * FaceHalfSize(face.Get<Piece>()).x);
            }
            pads += (pads > 0.0 ? 2.0 * kGap : 0.0) + 2.0 * halfOf(face).x;
            padsTall = std::max(padsTall, 2.0 * halfOf(face).y);
        }
    }
    double column = 0.0;
    bool controls = false;
    for (const pixie::Entity face : faces) {
        if (isControl(face.Get<Piece>().kind)) {
            column += 2.0 * halfOf(face).y + kGap + 40.0;
            controls = true;
        }
    }
    const double rowTall = std::max(padsTall, column);
    // The pads centered over the displays (or at the left without any); the controls beside them,
    // centered on the pads' height.
    double x = widest > 0.0 ? labels + (widest - pads) * 0.5 : 0.0;
    for (pixie::Entity face : faces) {
        if (isPad(face.Get<Piece>().kind)) {
            const pxVec2 half = halfOf(face);
            face.Get<Inside>().facePosition = pxPoint(x + half.x, (rowTall - 2.0 * half.y) * 0.5 + half.y);
            x += 2.0 * half.x + 2.0 * kGap;
        }
    }
    double y = (rowTall - column) * 0.5;
    for (pixie::Entity face : faces) {
        if (isControl(face.Get<Piece>().kind)) {
            const pxVec2 half = halfOf(face);
            face.Get<Inside>().facePosition = pxPoint(x + 64.0, y + half.y);
            y += 2.0 * half.y + kGap + 40.0;
        }
    }
    double width = controls ? x + 128.0 : std::max(x - 2.0 * kGap, 0.0);

    // The displays under the row.
    y = rowTall > 0.0 ? rowTall + 2.0 * kGap : 0.0;
    for (pixie::Entity face : displays) {
        const pxVec2 half = halfOf(face);
        face.Get<Inside>().facePosition = pxPoint(labels + widest - half.x, y + half.y);
        y += 2.0 * half.y + kGap;
        width = std::max(width, labels + widest);
    }
    const double height = y > rowTall ? y - kGap : rowTall;
    return pxVec2(width, height);
}

} // namespace

bool IsInterface(PieceKind kind) {
    return kind == PieceKind::Pinpad || kind == PieceKind::Keypad || kind == PieceKind::Button || kind == PieceKind::Display ||
           kind == PieceKind::Display8 || kind == PieceKind::Probe;
}

double FaceScale(PieceKind kind) {
    switch (kind) {
    case PieceKind::Button:
    case PieceKind::Power:
        return 2.5;
    case PieceKind::Pinpad:
    case PieceKind::Keypad:
        return 1.5;
    default:
        return 1.0;
    }
}

bool OnPiece(pixie::Entity piece, pxPoint point) {
    const Piece& p = piece.Get<Piece>();
    const pixie::Transform2D& transform = piece.Get<pixie::Transform2D>();
    const auto* inside = piece.TryGet<Inside>();
    if (inside == nullptr || !inside->onFace || p.kind != PieceKind::Power) {
        return BodyContains(p, transform, point);
    }
    // A switch on a face: its box, upright at its face scale.
    const pxVec2 half = FaceHalfSize(p) * inside->faceScale;
    return std::abs(point.x - transform.position.x) <= half.x && std::abs(point.y - transform.position.y) <= half.y;
}

pxVec2 FaceHalfSize(const Piece& piece) {
    switch (piece.kind) {
    case PieceKind::Power:
        return pxVec2(20.0, 14.0);
    case PieceKind::Pinpad:
        return pxVec2(BoxHalfSize(piece).x, 52.0 * kPinpadScale + 8.0);
    case PieceKind::Display8:
        return pxVec2(BoxHalfSize(piece).x, 54.0 * kDisplay8Scale + 12.0);
    case PieceKind::Display:
        return pxVec2(BoxHalfSize(piece).x, 66.0);
    default:
        return BoxHalfSize(piece);
    }
}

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
        .Tooltip("Its scale in the chip's content space; a negative X mirrors it.")
        .Field<&Inside::face>("face")
        .Tooltip("Whether it is on its device's face.")
        .Field<&Inside::facePosition>("facePosition")
        .Label("face position")
        .Tooltip("Where it lies on its device's face, in the box's own space.")
        .Field<&Inside::faceScale>("faceScale")
        .Label("face scale")
        .Tooltip("How much larger it is on its device's face than in the circuit.")
        .Range(0.1, 16.0);
    types.Add<Chip>("Chip")
        .Field<&Chip::assembly>("assembly")
        .Tooltip("Original assembly source for a programmable ROM.")
        .Field<&Chip::board>("board")
        .Field<&Chip::contentCenter>("contentCenter")
        .Field<&Chip::locked>("locked")
        .Field<&Chip::name>("name")
        .Tooltip("The template the chip was placed from.")
        .Field<&Chip::contentScale>("contentScale")
        .Label("content scale")
        .Tooltip("The scale its content is drawn at, so that it fits the box.")
        .Range(0.001, 1.0)
        .Field<&Chip::device>("device")
        .Tooltip("Whether it is a device: its interface pieces on its face, its circuit sealed behind it.");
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

pixie::Transform2D ChipLocalTransform(pixie::Entity entity) {
    const auto* inside = entity.TryGet<Inside>();
    if (inside == nullptr) return entity.Get<pixie::Transform2D>();
    auto local = LocalTransform(*inside);
    if (const auto* moved = entity.TryGet<BoardDisplacement>()) local.position = local.position + moved->offset;
    const auto* piece = entity.TryGet<Piece>();
    if (inside->port < 0 || piece == nullptr) return local;
    const auto parent = entity.GetWorld().Wrap(inside->chip);
    if (!parent.Has<Chip>() || !parent.Has<Piece>()) return local;
    if (ViewedChip(entity.GetWorld()) == inside->chip && parent.Get<Chip>().locked) return local;
    const bool input = IsInputPort(piece->kind);
    if (!input && !IsOutputPort(piece->kind)) return local;
    const auto geometry = GeometryOf(parent.Get<Piece>(), pixie::Transform2D{});
    const auto& pins = input ? geometry.inputs : geometry.outputs;
    const auto index = static_cast<std::size_t>(inside->port);
    const double scale = parent.Get<Chip>().contentScale;
    if (index >= pins.size() || scale <= 0.0) return local;
    const auto center = parent.Get<Chip>().contentCenter;
    local.position = pxPoint(center.x + pins[index].base.x / scale, center.y + pins[index].base.y / scale);
    const auto outward = pins[index].out;
    local.rotation = std::atan2(input ? -outward.y : outward.y, input ? -outward.x : outward.x);
    local.scale = pxVec2(std::abs(local.scale.x), std::abs(local.scale.y));
    const auto body = GeometryOf(*piece, pixie::Transform2D{{0.0, 0.0}, local.rotation, local.scale}).body;
    const auto edge = input ? pxPoint::Lerp(body[0], body[3], 0.5) : pxPoint::Lerp(body[1], body[2], 0.5);
    local.position = local.position - pxVec2(edge.x, edge.y);
    return local;
}

pixie::Transform2D ContentTransform(pixie::Entity chip) {
    const double scale = chip.Has<Chip>() ? chip.Get<Chip>().contentScale : 1.0;
    const auto center = chip.Has<Chip>() ? chip.Get<Chip>().contentCenter : pxPoint(0.0, 0.0);
    return Compose(chip.Get<pixie::Transform2D>(), pixie::Transform2D{pxPoint(-center.x * scale, -center.y * scale), 0.0, pxVec2(scale, scale)});
}

pxRect ChipEditorBounds(pixie::Entity chip) {
    const auto& box = chip.Get<Chip>();
    const auto half = BoxHalfSize(chip.Get<Piece>());
    return {box.contentCenter.x - half.x / box.contentScale, box.contentCenter.y - half.y / box.contentScale,
        2.0 * half.x / box.contentScale, 2.0 * half.y / box.contentScale};
}

void ResizeChipBounds(pixie::World& world, pixie::Entity chip, const pxRect& bounds) {
    auto& box = chip.Get<Chip>();
    if (box.device || bounds.width <= 0.0 || bounds.height <= 0.0) return;
    auto& piece = chip.Get<Piece>();
    const auto geometry = GeometryOf(piece, pixie::Transform2D{});
    const auto oldCenter = box.contentCenter;
    const pxPoint center(bounds.x + bounds.width * 0.5, bounds.y + bounds.height * 0.5);
    // A port follows its own wall; its position along the wall stays fixed until clamped.
    const auto movePins = [&](auto& positions, const auto& pins) {
        positions.resize(pins.size());
        for (std::size_t i = 0; i < pins.size(); ++i) {
            const auto at = pins[i].base;
            if (std::abs(pins[i].out.x) > 0.5) {
                const double y = oldCenter.y + at.y / box.contentScale;
                positions[i] = {pins[i].out.x < 0.0 ? -1.0 : 1.0, std::clamp(2.0 * (y - center.y) / bounds.height, -0.9, 0.9)};
            } else {
                const double x = oldCenter.x + at.x / box.contentScale;
                positions[i] = {std::clamp(2.0 * (x - center.x) / bounds.width, -0.9, 0.9), pins[i].out.y < 0.0 ? -1.0 : 1.0};
            }
        }
    };
    movePins(piece.inputPositions, geometry.inputs);
    movePins(piece.outputPositions, geometry.outputs);
    // Move the physical box center so reopening it in its parent preserves content placement too.
    auto local = chip.Has<Inside>() ? LocalTransform(chip.Get<Inside>()) : chip.Get<pixie::Transform2D>();
    const auto moved = Compose(local, pixie::Transform2D{{(center.x - oldCenter.x) * box.contentScale,
        (center.y - oldCenter.y) * box.contentScale}, 0.0, {1.0, 1.0}});
    if (auto* inside = chip.TryGet<Inside>()) inside->position = moved.position;
    chip.Get<pixie::Transform2D>().position = moved.position;
    box.contentCenter = center;
    piece.width = bounds.width * box.contentScale;
    piece.height = bounds.height * box.contentScale;
    for (auto id = chip.Id(); id != entt::null; id = ChipOf(world, id))
        if (auto* outer = world.Registry().try_get<Chip>(id)) outer->placed = false;
    world.ResetInterpolation(chip);
    RouteWiresOf(world, chip);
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
    // Sealed, its content shows only once its gear reveals it, at any zoom; the viewed chip is not
    // drawn at all.
    (void)zoom;
    const auto* box = chip.TryGet<Chip>();
    return box != nullptr && box->placed && box->placedOpen && chip.Id() != ViewedChip(chip.GetWorld());
}

namespace {

// Every chip's ports, kept with the World, made again only after a piece is put in or taken out of a
// chip, or its ports are numbered again.
struct PortIndex {
    std::unordered_map<entt::entity, ChipPorts> ports;
    bool stale = true;
};

void MarkPortsStale(entt::registry& registry, entt::entity) {
    if (auto* index = registry.ctx().find<PortIndex>()) {
        index->stale = true;
    }
}

const PortIndex& PortIndexOf(pixie::World& world) {
    entt::registry& registry = world.Registry();
    if (!registry.ctx().contains<PortIndex>()) {
        registry.ctx().emplace<PortIndex>();
        registry.on_construct<Inside>().connect<&MarkPortsStale>();
        registry.on_destroy<Inside>().connect<&MarkPortsStale>();
    }
    auto& index = registry.ctx().get<PortIndex>();
    if (index.stale) {
        index.ports.clear();
        for (const auto [id, inside, piece] : registry.view<const Inside, const Piece>().each()) {
            if (inside.port < 0 || (!IsInputPort(piece.kind) && !IsOutputPort(piece.kind))) {
                continue;
            }
            ChipPorts& ports = index.ports[inside.chip];
            auto& list = IsInputPort(piece.kind) ? ports.inputs : ports.outputs;
            const auto at = static_cast<std::size_t>(inside.port);
            if (list.size() <= at) {
                list.resize(at + 1);
            }
            list[at] = world.Wrap(id);
        }
        index.stale = false;
    }
    return index;
}

} // namespace

ChipPorts PortsOf(pixie::World& world, pixie::Entity chip) {
    const PortIndex& index = PortIndexOf(world);
    const auto found = index.ports.find(chip.Id());
    return found == index.ports.end() ? ChipPorts{} : found->second;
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

pixie::Entity EditingChip(pixie::World& world) {
    const auto id = ViewedChip(world);
    if (id == entt::null) return {};
    const auto chip = world.Wrap(id);
    return chip.Has<Chip>() && !chip.Get<Chip>().locked ? chip : pixie::Entity{};
}

bool OnEditableLevel(pixie::Entity entity) {
    auto& world = entity.GetWorld();
    const auto viewed = ViewedChip(world);
    const auto* inside = entity.TryGet<Inside>();
    return viewed == entt::null ? inside == nullptr : EditingChip(world) && inside != nullptr && inside->chip == viewed;
}

void RefreshChipPorts(pixie::World& world, pixie::Entity chip) {
    std::vector<pixie::Entity> inputs, outputs;
    for (const auto [id, inside, piece] : world.Registry().view<const Inside, const Piece>().each()) {
        if (inside.chip != chip.Id()) continue;
        if (IsInputPort(piece.kind)) inputs.push_back(world.Wrap(id));
        if (IsOutputPort(piece.kind)) outputs.push_back(world.Wrap(id));
    }
    auto& piece = chip.Get<Piece>();
    const auto remap = [&](std::vector<pixie::Entity>& ports, bool output) {
        std::stable_sort(ports.begin(), ports.end(), [](pixie::Entity a, pixie::Entity b) {
            const int x = a.Get<Inside>().port, y = b.Get<Inside>().port;
            return (x < 0 ? 100000 : x) < (y < 0 ? 100000 : y);
        });
        const auto oldGeometry = GeometryOf(piece, pixie::Transform2D{});
        const auto& oldPins = output ? oldGeometry.outputs : oldGeometry.inputs;
        std::map<int, int> mapped;
        std::vector<pxPoint> positions;
        const auto half = BoxHalfSize(piece);
        for (std::size_t i = 0; i < ports.size(); ++i) {
            auto& inside = ports[i].Get<Inside>();
            const int old = inside.port;
            if (old >= 0) mapped[old] = static_cast<int>(i);
            positions.push_back(old >= 0 && static_cast<std::size_t>(old) < oldPins.size()
                ? pxPoint(oldPins[static_cast<std::size_t>(old)].base.x / half.x, oldPins[static_cast<std::size_t>(old)].base.y / half.y)
                : pxPoint(output ? 1.0 : -1.0, (static_cast<double>(i) - (ports.size() - 1) * 0.5) * kPinPitch / half.y));
            inside.port = static_cast<int>(i);
        }
        std::vector<pixie::Entity> broken;
        world.Each<Wire>([&](pixie::Entity e, Wire& wire) {
            if ((output ? wire.from : wire.to) != chip.Id()) return;
            int& index = output ? wire.fromPin : wire.toPin;
            if (!mapped.contains(index)) broken.push_back(e); else index = mapped[index];
        });
        for (auto e : broken) e.Destroy();
        (output ? piece.outputPositions : piece.inputPositions) = std::move(positions);
        (output ? piece.outputs : piece.inputs) = static_cast<int>(ports.size());
    };
    remap(inputs, false);
    remap(outputs, true);
    MarkPortsStale(world.Registry(), entt::null);
    MarkWiresChanged(world);
    chip.Get<Chip>().placed = false;
    MarkPieceDirty(chip);
}

void AttachToEditingChip(pixie::World& world, pixie::Entity entity) {
    const auto chip = EditingChip(world);
    if (!chip || entity.Has<Inside>()) return;
    const auto transform = entity.Get<pixie::Transform2D>();
    entity.Add<Inside>(Inside{chip.Id(), -1, transform.position, transform.rotation, transform.scale});
    if (entity.Has<Piece>()) RefreshChipPorts(world, chip);
    chip.Get<Chip>().placed = false;
}

void MoveChipPin(pixie::World& world, pixie::Entity chip, bool output, int index, pxPoint local) {
    auto& piece = chip.Get<Piece>();
    const auto half = BoxHalfSize(piece);
    const auto geometry = GeometryOf(piece, pixie::Transform2D{});
    const auto& pins = output ? geometry.outputs : geometry.inputs;
    if (index < 0 || static_cast<std::size_t>(index) >= pins.size()) return;
    auto& positions = output ? piece.outputPositions : piece.inputPositions;
    if (positions.size() != pins.size()) {
        positions.clear();
        for (const auto& pin : pins) positions.emplace_back(pin.base.x / half.x, pin.base.y / half.y);
    }
    const double x = local.x / half.x, y = local.y / half.y;
    positions[static_cast<std::size_t>(index)] = std::abs(x) >= std::abs(y)
        ? pxPoint(x < 0.0 ? -1.0 : 1.0, std::clamp(y, -0.9, 0.9))
        : pxPoint(std::clamp(x, -0.9, 0.9), y < 0.0 ? -1.0 : 1.0);
    chip.Get<Chip>().placed = false;
    RouteWiresOf(world, chip);
    PlaceContents(world, nullptr);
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

pixie::Entity MakeChip(pixie::World& world, std::span<const pixie::Entity> entities, std::string name, pxPoint at, bool place, bool preserveOrigin) {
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
    // What the content covers: every piece's body and pins (a chip inside is as wide as its box), and
    // every wire's bends; its middle is the content's 0, 0, so the box fits it all around.
    double minX = 0.0;
    double maxX = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
    bool any = false;
    const auto cover = [&](pxPoint point) {
        minX = any ? std::min(minX, point.x) : point.x;
        maxX = any ? std::max(maxX, point.x) : point.x;
        minY = any ? std::min(minY, point.y) : point.y;
        maxY = any ? std::max(maxY, point.y) : point.y;
        any = true;
    };
    for (const pixie::Entity entity : top) {
        if (const auto* wire = entity.TryGet<Wire>()) {
            for (const pxPoint bend : wire->bends) {
                cover(bend);
            }
            continue;
        }
        const auto* piece = entity.TryGet<Piece>();
        const auto* transform = entity.TryGet<pixie::Transform2D>();
        if (piece == nullptr || transform == nullptr) {
            continue;
        }
        const PieceGeometry geometry = GeometryOf(*piece, *transform);
        for (const pxPoint corner : geometry.body) {
            cover(corner);
        }
        for (const Pin& pin : geometry.inputs) {
            cover(pin.end);
        }
        for (const Pin& pin : geometry.outputs) {
            cover(pin.end);
        }
        cover(transform->position);
    }
    const pxVec2 middle(any && !preserveOrigin ? (minX + maxX) * 0.5 : 0.0, any && !preserveOrigin ? (minY + maxY) * 0.5 : 0.0);

    pixie::Entity chip = world.Create(name);
    chip.Add<pixie::Transform2D>(pixie::Transform2D{at, 0.0, pxVec2(1.0, 1.0)});
    Piece& box = chip.Add<Piece>();
    box.kind = PieceKind::Chip;
    box.label = name;
    chip.Add<Chip>(Chip{name, 1.0});
    chip.Add<PieceState>();
    pixie::AddToScene(chip);

    // A device: interface pieces at its top. They go on its face, and so do its power sources, as its
    // switches: neither is a pin.
    const bool device = std::any_of(top.begin(), top.end(), [](pixie::Entity entity) {
        const auto* piece = entity.TryGet<Piece>();
        return piece != nullptr && IsInterface(piece->kind);
    });
    std::vector<pixie::Entity> faces;
    std::vector<pixie::Entity> inputs;
    std::vector<pixie::Entity> outputs;
    const double left = minX - middle.x;
    const double right = maxX - middle.x;
    const double up = minY - middle.y;
    const double down = maxY - middle.y;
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
        if (device && (IsInterface(piece->kind) || piece->kind == PieceKind::Power)) {
            entity.Get<Inside>().face = true;
            faces.push_back(entity);
        } else if (IsInputPort(piece->kind)) {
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
    if (preserveOrigin) {
        const auto byOrder = [](pixie::Entity a, pixie::Entity b) {
            const int x = a.Get<Piece>().portOrder, y = b.Get<Piece>().portOrder;
            return (x < 0 ? 100000 : x) < (y < 0 ? 100000 : y);
        };
        std::stable_sort(inputs.begin(), inputs.end(), byOrder);
        std::stable_sort(outputs.begin(), outputs.end(), byOrder);
    }
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        inputs[i].Get<Inside>().port = static_cast<int>(i);
    }
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        outputs[i].Get<Inside>().port = static_cast<int>(i);
    }
    MarkPortsStale(world.Registry(), entt::null);
    box.inputs = static_cast<int>(inputs.size());
    box.outputs = static_cast<int>(outputs.size());

    // The box is as tall as its pins need and as wide as its content's shape asks, from the usual
    // width to kChipMostWide times its height and kChipWidest; the content, every body in it whole,
    // fits it with a margin for the pins' labels.
    constexpr double kMargin = 48.0;
    const double width = right - left + 2.0 * kMargin;
    const double height = down - up + 2.0 * kMargin;
    if (device) {
        // A device's box is its face, with room beside it for the pins' labels; the face under the band
        // that holds its name.
        chip.Get<Chip>().device = true;
        const pxVec2 face = LayoutFace(faces);
        const double before = inputs.empty() ? 0.0 : kMargin;
        const double after = outputs.empty() ? 0.0 : kMargin;
        box.width = std::max(face.x + 2.0 * kFaceMargin + before + after, 2.0 * kChipHalfWidth);
        box.height = face.y + 2.0 * kFaceMargin + kFaceBand;
        const pxVec2 half = BoxHalfSize(box);
        const pxPoint corner(-face.x * 0.5 + (before - after) * 0.5, -half.y + kFaceMargin + kFaceBand);
        for (pixie::Entity entity : faces) {
            pxPoint& onFace = entity.Get<Inside>().facePosition;
            onFace = pxPoint(corner.x + onFace.x, corner.y + onFace.y);
        }
    } else {
        const double tall = 2.0 * BoxHalfSize(box).y;
        const double widest = std::max(2.0 * kChipHalfWidth, std::min(kChipMostWide * tall, kChipWidest));
        box.width = std::clamp(tall * width / height, 2.0 * kChipHalfWidth, widest);
    }
    const pxVec2 half = BoxHalfSize(box);
    chip.Get<Chip>().contentScale = std::min({(2.0 * half.x - 24.0) / width, (2.0 * half.y - 12.0) / height, 1.0});

    for (pixie::Entity entity : top) {
        if (entity.Has<Wire>()) {
            RouteAgain(world, entity);
        }
        MarkPieceDirty(entity);
    }
    if (place) {
        PlaceContents(world, nullptr);
    }
    return chip;
}

bool PlaceContents(pixie::World& world, const pixie::Camera2D*) {
    entt::registry& registry = world.Registry();
    View& view = ViewOf(world);
    const entt::entity viewed = ViewedChip(world);
    if (viewed != view.placed) {
        // In or out of a chip: the top shows only at the top, and every chip is placed again, since
        // what lies under the viewed chip moves with it.
        for (const auto [id, piece] : registry.view<const Piece>(entt::exclude<Inside>).each()) {
            Show(world.Wrap(id), viewed == entt::null);
        }
        for (const auto [id, wire] : registry.view<const Wire>(entt::exclude<Inside>).each()) {
            Show(world.Wrap(id), viewed == entt::null);
        }
        for (auto [id, chip] : registry.view<Chip>().each()) {
            chip.placed = false;
        }
        view.placed = viewed;
    }
    std::vector<pixie::Entity> roots;
    bool changed = false;
    for (const auto [id, chip] : registry.view<const Chip>().each()) {
        if (!registry.all_of<Inside>(id)) {
            roots.push_back(world.Wrap(id));
            changed = changed || !PlacedAsIs(roots.back(), viewed == entt::null, viewed);
        }
    }
    // Every chip placed as it is: nothing to do, and no need to know every chip's content.
    if (!changed) {
        return false;
    }
    const auto children = Children(world);
    for (const pixie::Entity chip : roots) {
        Place(world, children, chip, viewed == entt::null, viewed);
    }
    return true;
}

entt::entity ViewedChip(pixie::World& world) {
    const entt::entity chip = ViewOf(world).chip;
    return world.Registry().valid(chip) && world.Registry().all_of<Chip>(chip) ? chip : entt::null;
}

void ViewChip(pixie::World& world, entt::entity chip) {
    ViewOf(world).chip = chip;
}

bool OnView(pixie::Entity entity) {
    const auto* inside = entity.TryGet<Inside>();
    return inside == nullptr ? ViewedChip(entity.GetWorld()) == entt::null : inside->shown;
}

void RevealChip(pixie::World& world, pixie::Entity chip, bool revealed) {
    if (auto* box = chip.TryGet<Chip>()) {
        box->revealed = revealed;
    }
    // Placing starts at the chips at the top, and each chip skips what is as it was: the chips
    // around it are placed again too, down to it.
    for (entt::entity id = chip.Id(); id != entt::null; id = ChipOf(world, id)) {
        if (auto* around = world.Registry().try_get<Chip>(id)) {
            around->placed = false;
        }
    }
}

void ResizeChip(pixie::World& world, pixie::Entity chip, double width, double height) {
    auto* box = chip.TryGet<Chip>();
    if (box == nullptr || box->device) {
        return;
    }
    Piece& piece = chip.Get<Piece>();
    piece.width = std::max(width, 2.0 * kChipHalfWidth);
    piece.height = std::max(height, 0.0);
    // As MakeChip fits it: the content's bounds with a margin, in the box less room for the pins.
    constexpr double kMargin = 48.0;
    const pxRect bounds = ContentBounds(world, chip);
    const pxVec2 half = BoxHalfSize(piece);
    if (bounds.width > 0.0 && bounds.height > 0.0) {
        box->contentScale = std::min({(2.0 * half.x - 24.0) / (bounds.width + 2.0 * kMargin),
                                      (2.0 * half.y - 12.0) / (bounds.height + 2.0 * kMargin), 1.0});
    }
    for (entt::entity id = chip.Id(); id != entt::null; id = ChipOf(world, id)) {
        if (auto* outer = world.Registry().try_get<Chip>(id)) {
            outer->placed = false;
        }
    }
    world.ResetInterpolation(chip);
    RouteWiresOf(world, chip);
}

std::vector<pixie::Entity> TurnInside(pixie::World& world, pixie::Entity piece, bool turn) {
    std::vector<pixie::Entity> turned;
    const auto* inside = piece.TryGet<Inside>();
    const auto* chip = inside != nullptr && world.Registry().valid(inside->chip) ? world.Registry().try_get<Chip>(inside->chip) : nullptr;
    if (chip == nullptr || !piece.Has<Piece>()) {
        return turned;
    }
    const std::string name = chip->name;
    const PieceKind kind = piece.Get<Piece>().kind;
    entt::registry& registry = world.Registry();
    // Each chip of the name's pieces around their mean: a copy placed after a turn has its content's
    // middle elsewhere (its bounds changed), the same for all of its pieces.
    std::unordered_map<entt::entity, std::pair<pxVec2, double>> sums;
    for (const auto [id, other, p] : registry.view<const Inside, const Piece>().each()) {
        const auto* box = registry.valid(other.chip) ? registry.try_get<Chip>(other.chip) : nullptr;
        if (box != nullptr && box->name == name) {
            auto& [sum, count] = sums[other.chip];
            sum = sum + pxVec2(other.position.x, other.position.y);
            count += 1.0;
        }
    }
    const auto around = [&](const Inside& of) {
        const auto& [sum, count] = sums[of.chip];
        return pxPoint(of.position.x - sum.x / count, of.position.y - sum.y / count);
    };
    const pxPoint at = around(*inside);
    for (const auto [id, other, p] : registry.view<Inside, const Piece>().each()) {
        const auto* box = registry.valid(other.chip) ? registry.try_get<Chip>(other.chip) : nullptr;
        if (box == nullptr || box->name != name || p.kind != kind) {
            continue;
        }
        const pxPoint here = around(other);
        if (std::abs(here.x - at.x) > 1e-6 || std::abs(here.y - at.y) > 1e-6) {
            continue;
        }
        if (turn) {
            // A quarter clockwise on screen (Y down), as R turns a piece at the top.
            other.rotation = std::remainder(other.rotation + 3.14159265358979323846 / 2.0, 2.0 * 3.14159265358979323846);
        } else {
            other.scale.x = -other.scale.x;
        }
        turned.push_back(world.Wrap(id));
    }
    for (const pixie::Entity each : turned) {
        RouteWiresOf(world, each);
        MarkPieceDirty(each);
        // Placed again, from the top down to it.
        for (entt::entity id = ChipOf(world, each.Id()); id != entt::null; id = ChipOf(world, id)) {
            if (auto* outer = registry.try_get<Chip>(id)) {
                outer->placed = false;
            }
        }
    }
    return turned;
}

pxRect ContentBounds(pixie::World& world, pixie::Entity chip) {
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    bool any = false;
    for (const auto [id, inside, piece] : world.Registry().view<const Inside, const Piece>().each()) {
        if (inside.chip != chip.Id()) {
            continue;
        }
        for (const pxPoint corner : GeometryOf(piece, LocalTransform(inside)).body) {
            left = any ? std::min(left, corner.x) : corner.x;
            right = any ? std::max(right, corner.x) : corner.x;
            top = any ? std::min(top, corner.y) : corner.y;
            bottom = any ? std::max(bottom, corner.y) : corner.y;
            any = true;
        }
    }
    return pxRect(left, top, right - left, bottom - top);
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
                path->width = WireWidth(world, *wire);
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
    MarkWiresChanged(world);
    chip.Destroy();
    for (pixie::Entity entity : children) {
        if (entity.Has<Wire>()) {
            RouteAgain(world, entity);
        }
        MarkPieceDirty(entity);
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
