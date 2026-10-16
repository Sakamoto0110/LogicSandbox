#include "Pieces.hpp"

#include "GateShapes.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Shape.hpp"
#include "pixie/runtime/Sprite.hpp"
#include "pixie/runtime/SpriteDrawing.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

constexpr std::array<std::string_view, kPieceKindCount> kNames = {
    "And", "Or", "Not", "Xor", "Nand", "Nor", "Xnor", "Buf", "Power", "Lamp", "Relay", "In", "Out", "Clock", "Chip"};
constexpr std::array<std::string_view, kPieceKindCount> kDisplayNames = {
    "AND", "OR", "NOT", "XOR", "NAND", "NOR", "XNOR", "BUF", "power source", "lamp", "relay", "input port", "output port",
    "clock", "chip"};
constexpr std::array<std::string_view, 8> kGateSprites = {"and", "or", "not", "xor", "nand", "nor", "xnor", "buf"};

constexpr std::size_t Index(PieceKind kind) {
    return static_cast<std::size_t>(kind);
}

// A sprite of kSpritePixels drawn kPieceSize wide: the sprite every piece but the relay is.
pixie::Sprite PieceSprite() {
    return pixie::Sprite{};
}

pxVec2 SpritePixels() {
    return {kSpritePixels, kSpritePixels};
}

// The side a piece of `shape` takes `count` inputs on: the left when it can, else the first that can.
int InputSide(const GateShape& shape, int count) {
    if (!shape.Inputs(GateShape::kLeft, count).empty()) {
        return GateShape::kLeft;
    }
    for (int side = 0; side < 4; ++side) {
        if (!shape.Inputs(side, count).empty()) {
            return side;
        }
    }
    return GateShape::kLeft;
}

// A point of a relay's own space in the World: mirrored by the sign of the scale's X, then turned.
pxPoint RelayPoint(const pixie::Transform2D& transform, pxPoint local) {
    const double x = transform.scale.x < 0.0 ? -local.x : local.x;
    const double c = std::cos(transform.rotation);
    const double s = std::sin(transform.rotation);
    return pxPoint(transform.position.x + c * x - s * local.y, transform.position.y + s * x + c * local.y);
}

pxVec2 Normalized(pxVec2 v) {
    const double length = std::hypot(v.x, v.y);
    return length > 0.0 ? v / length : pxVec2(1.0, 0.0);
}

// A point of a box's own space in the World: scaled (mirrored by a negative X), then turned and moved.
pxPoint BoxPoint(const pixie::Transform2D& transform, pxPoint local) {
    const double x = local.x * transform.scale.x;
    const double y = local.y * transform.scale.y;
    const double c = std::cos(transform.rotation);
    const double s = std::sin(transform.rotation);
    return pxPoint(transform.position.x + c * x - s * y, transform.position.y + s * x + c * y);
}

// The heights of `count` pins kPinPitch apart, centered on the box.
double PinHeight(int index, int count) {
    return (index - (count - 1) * 0.5) * kPinPitch;
}

} // namespace

std::vector<std::string> PieceKindNames() {
    return {kNames.begin(), kNames.end()};
}

std::string_view DisplayName(PieceKind kind) {
    return kDisplayNames[Index(kind)];
}

bool IsGate(PieceKind kind) {
    return Index(kind) < kGateSprites.size();
}

bool IsInputPort(PieceKind kind) {
    return kind == PieceKind::Power || kind == PieceKind::In;
}

bool IsOutputPort(PieceKind kind) {
    return kind == PieceKind::Lamp || kind == PieceKind::Out;
}

bool IsBox(PieceKind kind) {
    return kind == PieceKind::In || kind == PieceKind::Out || kind == PieceKind::Clock || kind == PieceKind::Chip;
}

int InputCount(PieceKind kind, int requested) {
    switch (kind) {
    case PieceKind::Power:
    case PieceKind::Clock:
        return 0;
    case PieceKind::Not:
    case PieceKind::Buf:
    case PieceKind::Lamp:
    case PieceKind::Relay:
    case PieceKind::In:
    case PieceKind::Out:
        return 1;
    case PieceKind::Chip:
        return std::max(requested, 0);
    default:
        return std::clamp(requested, 1, 4);
    }
}

int OutputCount(const Piece& piece) {
    switch (piece.kind) {
    case PieceKind::Lamp:
        return 0;
    case PieceKind::Chip:
        return std::max(piece.outputs, 0);
    default:
        return 1;
    }
}

pxVec2 BoxHalfSize(const Piece& piece) {
    switch (piece.kind) {
    case PieceKind::In:
    case PieceKind::Out:
        return pxVec2(16.0, 10.0);
    case PieceKind::Clock:
        return pxVec2(18.0, 18.0);
    case PieceKind::Chip: {
        const int pins = std::max({InputCount(piece.kind, piece.inputs), OutputCount(piece), 1});
        return pxVec2(kChipHalfWidth, pins * kPinPitch * 0.5 + 8.0);
    }
    default:
        return pxVec2(0.0, 0.0);
    }
}

bool Evaluate(const Piece& piece, const std::vector<bool>& inputs) {
    const int count = InputCount(piece.kind, piece.inputs);
    const auto at = [&](int i) { return static_cast<std::size_t>(i) < inputs.size() && inputs[static_cast<std::size_t>(i)]; };
    int ones = 0;
    for (int i = 0; i < count; ++i) {
        ones += at(i) ? 1 : 0;
    }
    switch (piece.kind) {
    case PieceKind::And:
        return ones == count;
    case PieceKind::Or:
        return ones > 0;
    case PieceKind::Not:
        return !at(0);
    case PieceKind::Xor:
        return ones % 2 == 1;
    case PieceKind::Nand:
        return ones != count;
    case PieceKind::Nor:
        return ones == 0;
    case PieceKind::Xnor:
        return ones % 2 == 0;
    case PieceKind::Buf:
    case PieceKind::Lamp:
    case PieceKind::Relay:
    case PieceKind::Out:
        return at(0);
    case PieceKind::Power:
    case PieceKind::Clock:
        return piece.on;
    case PieceKind::In:
        return at(0) || piece.on;
    case PieceKind::Chip:
        return false;
    }
    return false;
}

std::string SpriteName(const Piece& piece, bool lit) {
    if (IsGate(piece.kind)) {
        return std::string(kGateSprites[Index(piece.kind)]);
    }
    switch (piece.kind) {
    case PieceKind::Power:
        return piece.on ? "power-on" : "power-off";
    case PieceKind::Lamp:
        return lit ? "lamp-on" : "lamp-off";
    default:
        return {};
    }
}

std::string WorldImage(const Piece& piece, bool lit) {
    const std::string name = SpriteName(piece, lit);
    if (name.empty()) {
        return {};
    }
    return IsGate(piece.kind) ? std::format("assets/gate-{}-256.png", name) : std::format("assets/{}-256.png", name);
}

std::string IconImage(PieceKind kind, int size) {
    if (IsGate(kind)) {
        return std::format("assets/gate-{}-{}.png", kGateSprites[Index(kind)], size);
    }
    switch (kind) {
    case PieceKind::Power:
        return std::format("assets/power-on-{}.png", size);
    case PieceKind::Lamp:
        return std::format("assets/lamp-on-{}.png", size);
    default:
        return {};
    }
}

PieceGeometry GeometryOf(const Piece& piece, const pixie::Transform2D& transform) {
    PieceGeometry geometry;
    geometry.center = transform.position;
    const int count = InputCount(piece.kind, piece.inputs);

    if (IsBox(piece.kind)) {
        const pxVec2 half = BoxHalfSize(piece);
        const auto pin = [&](double side, double y) {
            Pin p;
            p.base = BoxPoint(transform, pxPoint(side * half.x, y));
            p.end = BoxPoint(transform, pxPoint(side * (half.x + kStub), y));
            p.out = Normalized(p.end - p.base);
            return p;
        };
        for (int i = 0; i < count; ++i) {
            geometry.inputs.push_back(pin(-1.0, PinHeight(i, count)));
        }
        const int outputs = OutputCount(piece);
        for (int i = 0; i < outputs; ++i) {
            geometry.outputs.push_back(pin(1.0, PinHeight(i, outputs)));
        }
        geometry.body = {BoxPoint(transform, pxPoint(-half.x, -half.y)), BoxPoint(transform, pxPoint(half.x, -half.y)),
                         BoxPoint(transform, pxPoint(half.x, half.y)), BoxPoint(transform, pxPoint(-half.x, half.y))};
        return geometry;
    }

    if (piece.kind == PieceKind::Relay) {
        const auto pin = [&](double side) {
            Pin p;
            p.base = RelayPoint(transform, pxPoint(side * kRelayRadius, 0.0));
            p.end = RelayPoint(transform, pxPoint(side * (kRelayRadius + kStub), 0.0));
            p.out = Normalized(p.end - p.base);
            return p;
        };
        geometry.inputs.push_back(pin(-1.0));
        geometry.outputs.push_back(pin(1.0));
        const double r = kRelayRadius;
        geometry.body = {RelayPoint(transform, pxPoint(-r, -r)), RelayPoint(transform, pxPoint(r, -r)),
                         RelayPoint(transform, pxPoint(r, r)), RelayPoint(transform, pxPoint(-r, r))};
        return geometry;
    }

    const GateShape* shape = FindGateShape(SpriteName(piece, false));
    if (shape == nullptr) {
        return geometry;
    }
    const pixie::Sprite sprite = PieceSprite();
    const auto at = [&](pxPoint uv) { return pixie::SpritePoint(sprite, transform, SpritePixels(), uv); };
    const auto pin = [&](pxPoint anchor, int side) {
        const pxPoint normal = SideNormal(side);
        Pin p;
        p.base = at(anchor);
        p.out = Normalized(at(pxPoint(anchor.x + normal.x * 0.01, anchor.y + normal.y * 0.01)) - p.base);
        p.end = p.base + p.out * kStub;
        return p;
    };
    if (count > 0) {
        const int side = InputSide(*shape, count);
        for (const pxPoint anchor : shape->Inputs(side, count)) {
            geometry.inputs.push_back(pin(anchor, side));
        }
    }
    if (shape->output && shape->outputSide) {
        geometry.outputs.push_back(pin(*shape->output, *shape->outputSide));
    }
    const pxRect& b = shape->body;
    geometry.body = {at(pxPoint(b.x, b.y)), at(pxPoint(b.x + b.width, b.y)), at(pxPoint(b.x + b.width, b.y + b.height)),
                     at(pxPoint(b.x, b.y + b.height))};
    return geometry;
}

bool BodyContains(const Piece& piece, const pixie::Transform2D& transform, pxPoint point) {
    if (IsBox(piece.kind)) {
        // The point in the box's own space: moved, turned back, and scaled back.
        const double c = std::cos(transform.rotation);
        const double s = std::sin(transform.rotation);
        const double dx = point.x - transform.position.x;
        const double dy = point.y - transform.position.y;
        const double sx = std::abs(transform.scale.x) > 1e-9 ? transform.scale.x : 1.0;
        const double sy = std::abs(transform.scale.y) > 1e-9 ? transform.scale.y : 1.0;
        const double x = (c * dx + s * dy) / sx;
        const double y = (-s * dx + c * dy) / sy;
        const pxVec2 half = BoxHalfSize(piece);
        return std::abs(x) <= half.x + 2.0 && std::abs(y) <= half.y + 2.0;
    }
    if (piece.kind == PieceKind::Relay) {
        return std::hypot(point.x - transform.position.x, point.y - transform.position.y) <= kRelayRadius + 2.0;
    }
    const GateShape* shape = FindGateShape(SpriteName(piece, false));
    if (shape == nullptr) {
        return false;
    }
    const auto uv = pixie::SpriteLocal(PieceSprite(), transform, SpritePixels(), point);
    const pxRect& b = shape->body;
    return uv && uv->x >= b.x && uv->x <= b.x + b.width && uv->y >= b.y && uv->y <= b.y + b.height;
}

pixie::Entity CreatePiece(pixie::World& world, PieceKind kind, pxPoint at) {
    pixie::Entity entity = world.Create(DisplayName(kind));
    const double scale = kind == PieceKind::Relay || IsBox(kind) ? 1.0 : kPieceSize / kSpritePixels;
    entity.Add<pixie::Transform2D>(pixie::Transform2D{at, 0.0, pxVec2(scale, scale)});
    Piece& piece = entity.Add<Piece>();
    piece.kind = kind;
    piece.inputs = InputCount(kind, 2);
    entity.Add<PieceState>();
    if (kind == PieceKind::In) {
        piece.on = false;
    }
    if (kind == PieceKind::Relay) {
        entity.Add<pixie::Shape>(pixie::Shape{pixie::ShapeKind::Circle, pxVec2(kRelayRadius, kRelayRadius), kLow});
    } else if (!IsBox(kind)) {
        entity.Add<pixie::Sprite>();
    }
    UpdateLook(entity, false);
    pixie::AddToScene(entity);
    return entity;
}

void UpdateLook(pixie::Entity entity, bool lit) {
    const Piece& piece = entity.Get<Piece>();
    if (auto* shape = entity.TryGet<pixie::Shape>(); shape != nullptr && piece.kind == PieceKind::Relay) {
        shape->color = lit ? kHigh : kLow;
    }
    if (auto* sprite = entity.TryGet<pixie::Sprite>(); sprite != nullptr && piece.kind != PieceKind::Relay) {
        sprite->image = WorldImage(piece, lit);
        sprite->color = IsGate(piece.kind) ? kBody : pxColorRgba(255, 255, 255);
        sprite->filter = pixie::SpriteFilter::Smooth;
    }
}

void DescribePiece(pixie::ComponentTypes& types) {
    types.Add<Piece>("Piece")
        .Field<&Piece::kind>("kind", PieceKindNames())
        .Tooltip("What the piece is: a gate, a power source, a lamp, a relay, a port, a clock, or a chip.")
        .Field<&Piece::inputs>("inputs")
        .Tooltip("How many inputs a gate has (1 to 4); NOT, BUF, the lamp, the relay, and the ports have one, a "
                 "power source and a clock none, a chip one per input port inside it.")
        .Range(0.0, 64.0, 1.0)
        .Field<&Piece::on>("on")
        .Tooltip("Whether a power source or an unwired In port is switched on, or a clock runs.")
        .Field<&Piece::label>("label")
        .Tooltip("A name shown beside the piece; a chip's pins take their ports' labels.")
        .Field<&Piece::period>("period")
        .Tooltip("A clock's half period, in seconds: how long its output stays at 0 or at 1.")
        .Range(0.0625, 8.0)
        .Field<&Piece::outputs>("outputs")
        .Tooltip("A chip's outputs, one per output port inside it.")
        .Range(0.0, 64.0, 1.0);
}
