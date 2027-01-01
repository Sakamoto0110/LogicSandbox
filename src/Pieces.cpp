#include "Pieces.hpp"

#include "GateShapes.hpp"
#include "Signals.hpp"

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
    "And", "Or", "Not", "Xor", "Nand", "Nor", "Xnor", "Buf", "Power", "Lamp", "Relay", "In", "Out", "Clock", "Chip",
    "Keypad", "Display", "Splitter", "Button", "Probe", "Pinpad", "Display8", "Pack", "Unpack"};
constexpr std::array<std::string_view, kPieceKindCount> kDisplayNames = {
    "AND", "OR", "NOT", "XOR", "NAND", "NOR", "XNOR", "BUF", "power source", "lamp", "relay", "input port", "output port",
    "clock", "chip", "keypad", "7-segment display", "splitter", "button", "probe", "pinpad", "numeric display",
    "bus pack", "bus unpack"};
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

pxVec2 Normalized(pxVec2 v) {
    const double length = std::hypot(v.x, v.y);
    return length > 0.0 ? v / length : pxVec2(1.0, 0.0);
}

// The heights of `count` pins kPinPitch apart, centered on the box.
double PinHeight(int index, int count) {
    return (index - (count - 1) * 0.5) * kPinPitch;
}

} // namespace

pxPoint BoxPoint(const pixie::Transform2D& transform, pxPoint local) {
    const double x = local.x * transform.scale.x;
    const double y = local.y * transform.scale.y;
    const double c = std::cos(transform.rotation);
    const double s = std::sin(transform.rotation);
    return pxPoint(transform.position.x + c * x - s * y, transform.position.y + s * x + c * y);
}

pxPoint BoxLocal(const pixie::Transform2D& transform, pxPoint world) {
    const double c = std::cos(transform.rotation);
    const double s = std::sin(transform.rotation);
    const double dx = world.x - transform.position.x;
    const double dy = world.y - transform.position.y;
    const double sx = std::abs(transform.scale.x) > 1e-9 ? transform.scale.x : 1.0;
    const double sy = std::abs(transform.scale.y) > 1e-9 ? transform.scale.y : 1.0;
    return pxPoint((c * dx + s * dy) / sx, (-s * dx + c * dy) / sy);
}

KeyRect KeypadKey(int digit) {
    // Rows of three, top to bottom: 7 8 9, 4 5 6, 1 2 3, and 0 in the middle of the last.
    const int row = digit == 0 ? 3 : 2 - (digit - 1) / 3;
    const int column = digit == 0 ? 1 : (digit - 1) % 3;
    return KeyRect{pxPoint((column - 1) * 24.0 - 6.0, (row - 1.5) * 24.0), 10.0};
}

std::optional<int> KeypadKeyAt(pxPoint local) {
    for (int digit = 0; digit <= 9; ++digit) {
        const KeyRect key = KeypadKey(digit);
        if (std::abs(local.x - key.center.x) <= key.half && std::abs(local.y - key.center.y) <= key.half) {
            return digit;
        }
    }
    return std::nullopt;
}

KeyRect PinpadKey(int key) {
    // Rows of three, top to bottom: 7 8 9, 4 5 6, 1 2 3, and C 0 OK.
    int row = 3;
    int column = 1;
    if (key == kPinpadClear) {
        column = 0;
    } else if (key == kPinpadOk) {
        column = 2;
    } else if (key != 0) {
        row = 2 - (key - 1) / 3;
        column = (key - 1) % 3;
    }
    return KeyRect{pxPoint(((column - 1) * 26.0 - 8.0) * kPinpadScale, (row - 1.5) * 26.0 * kPinpadScale), 11.0 * kPinpadScale};
}

std::optional<int> PinpadKeyAt(pxPoint local) {
    for (int key = 0; key <= kPinpadClear; ++key) {
        const KeyRect rect = PinpadKey(key);
        if (std::abs(local.x - rect.center.x) <= rect.half && std::abs(local.y - rect.center.y) <= rect.half) {
            return key;
        }
    }
    return std::nullopt;
}

int PinpadSteps(int key) {
    return key == kPinpadClear ? 1 : 3;
}

std::vector<bool> PinpadOutputs(int key, int phase) {
    std::vector<bool> outputs(13, false);
    if (phase <= 0 || key < 0) {
        return outputs;
    }
    if (key <= 9) {
        // D, then D and K, then D.
        outputs[static_cast<std::size_t>(key)] = true;
        outputs[kPinpadK] = phase == 2;
    } else if (key == kPinpadOk) {
        // OK, then nothing, then CLR.
        outputs[kPinpadOkOut] = phase == 1;
        outputs[kPinpadClr] = phase == 3;
    } else {
        outputs[kPinpadClr] = true;
    }
    return outputs;
}

int DisplayDigits(const Piece& piece) {
    return InputCount(piece.kind, piece.inputs) / 7;
}

pxPoint Display8Digit(int digit, int digits) {
    return pxPoint(((digits - 1) * 0.5 - digit) * 112.0 + 16.0, 0.0);
}

std::array<pxPoint, 2> DisplaySegment(int index) {
    constexpr double kX = 18.0;
    constexpr double kY = 54.0;
    constexpr double kIn = 4.0;
    switch (index) {
    case 0: return {pxPoint(-kX + kIn, -kY), pxPoint(kX - kIn, -kY)};    // a: top
    case 1: return {pxPoint(kX, -kY + kIn), pxPoint(kX, -kIn)};          // b: upper right
    case 2: return {pxPoint(kX, kIn), pxPoint(kX, kY - kIn)};            // c: lower right
    case 3: return {pxPoint(-kX + kIn, kY), pxPoint(kX - kIn, kY)};      // d: bottom
    case 4: return {pxPoint(-kX, kIn), pxPoint(-kX, kY - kIn)};          // e: lower left
    case 5: return {pxPoint(-kX, -kY + kIn), pxPoint(-kX, -kIn)};        // f: upper left
    default: return {pxPoint(-kX + kIn, 0.0), pxPoint(kX - kIn, 0.0)};   // g: middle
    }
}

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

bool RoutesOnly(PieceKind kind) {
    return kind == PieceKind::Splitter || kind == PieceKind::Relay || kind == PieceKind::Pack || kind == PieceKind::Unpack;
}

bool IsBox(PieceKind kind) {
    return kind == PieceKind::In || kind == PieceKind::Out || kind == PieceKind::Clock || kind == PieceKind::Chip ||
           kind == PieceKind::Keypad || kind == PieceKind::Display || kind == PieceKind::Button || kind == PieceKind::Probe ||
           kind == PieceKind::Pinpad || kind == PieceKind::Display8 || kind == PieceKind::Pack || kind == PieceKind::Unpack;
}

int InputCount(PieceKind kind, int requested) {
    switch (kind) {
    case PieceKind::Power:
    case PieceKind::Clock:
    case PieceKind::Keypad:
    case PieceKind::Button:
    case PieceKind::Pinpad:
        return 0;
    case PieceKind::Display:
        return 7;
    case PieceKind::Display8:
        // Whole digits of seven, 1 to kMostDigits.
        return std::clamp(requested / 7, 1, kMostDigits) * 7;
    case PieceKind::Probe:
        return std::clamp(requested, 1, kProbeMostInputs);
    case PieceKind::Pack:
    case PieceKind::Unpack:
        return std::clamp(requested, 1, kMostLanes);
    case PieceKind::Splitter:
        return 2;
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
    case PieceKind::Display:
    case PieceKind::Probe:
    case PieceKind::Display8:
        return 0;
    case PieceKind::Keypad:
        return 10;
    case PieceKind::Pinpad:
        return 13;
    case PieceKind::Pack:
    case PieceKind::Unpack:
        return InputCount(piece.kind, piece.inputs);
    case PieceKind::Splitter:
        return 2;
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
    case PieceKind::Button:
        return pxVec2(18.0, 18.0);
    case PieceKind::Probe:
        return pxVec2(100.0, std::max(InputCount(piece.kind, piece.inputs), 2) * kPinPitch * 0.5 + 8.0);
    case PieceKind::Keypad:
        return pxVec2(46.0, 10 * kPinPitch * 0.5 + 8.0);
    case PieceKind::Pinpad:
        return pxVec2(52.0 * kPinpadScale, piece.height > 0.0 ? piece.height * 0.5 : (13 * kPinPitch * 0.5 + 8.0) * kPinpadScale);
    case PieceKind::Display8: {
        const int inputs = InputCount(piece.kind, piece.inputs);
        return pxVec2(inputs / 7 * 60.0, piece.height > 0.0 ? piece.height * 0.5 : inputs * kPinPitch * 0.5 + 8.0);
    }
    case PieceKind::Pack:
    case PieceKind::Unpack:
        return pxVec2(10.0, piece.height > 0.0 ? piece.height * 0.5 : InputCount(piece.kind, piece.inputs) * kPinPitch * 0.5 + 8.0);
    case PieceKind::Display:
        return pxVec2(36.0, 7 * kPinPitch * 0.5 + 8.0);
    case PieceKind::Chip: {
        const int pins = std::max({InputCount(piece.kind, piece.inputs), OutputCount(piece), 1});
        const bool positioned = piece.inputPositions.size() >= static_cast<std::size_t>(InputPins(piece)) &&
            piece.outputPositions.size() >= static_cast<std::size_t>(OutputPins(piece));
        return pxVec2(piece.width > 0.0 ? piece.width * 0.5 : kChipHalfWidth,
            positioned && piece.height > 0.0 ? piece.height * 0.5 : std::max(pins * kPinPitch * 0.5 + 8.0, piece.height * 0.5));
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
    case PieceKind::Keypad:
    case PieceKind::Display:
    case PieceKind::Button:
    case PieceKind::Probe:
    case PieceKind::Pinpad:
    case PieceKind::Display8:
    case PieceKind::Pack:
    case PieceKind::Unpack:
        return false;
    case PieceKind::Splitter:
        return at(0);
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

int InputPins(const Piece& piece) {
    return piece.kind == PieceKind::Unpack ? 1 : InputCount(piece.kind, piece.inputs);
}

int OutputPins(const Piece& piece) {
    return piece.kind == PieceKind::Pack ? 1 : OutputCount(piece);
}

Lanes InputLanes(const Piece& piece, int pin) {
    return piece.kind == PieceKind::Unpack ? Lanes{0, InputCount(piece.kind, piece.inputs)} : Lanes{pin, 1};
}

Lanes OutputLanes(const Piece& piece, int pin) {
    return piece.kind == PieceKind::Pack ? Lanes{0, InputCount(piece.kind, piece.inputs)} : Lanes{pin, 1};
}

PieceGeometry GeometryOf(const Piece& piece, const pixie::Transform2D& transform) {
    PieceGeometry geometry;
    geometry.center = transform.position;
    const int count = InputPins(piece);

    if (IsBox(piece.kind)) {
        const pxVec2 half = BoxHalfSize(piece);
        const auto pin = [&](double side, double y) {
            Pin p;
            p.base = BoxPoint(transform, pxPoint(side * half.x, y));
            p.end = BoxPoint(transform, pxPoint(side * (half.x + kStub), y));
            p.out = Normalized(p.end - p.base);
            return p;
        };
        const auto placedPin = [&](const std::vector<pxPoint>& positions, int index, double side, int total) {
            if (static_cast<std::size_t>(index) >= positions.size()) return pin(side, PinHeight(index, total));
            const pxPoint at = positions[static_cast<std::size_t>(index)];
            const bool vertical = std::abs(at.x) >= std::abs(at.y);
            const pxVec2 outward = vertical ? pxVec2(at.x < 0.0 ? -1.0 : 1.0, 0.0) : pxVec2(0.0, at.y < 0.0 ? -1.0 : 1.0);
            const pxPoint base(at.x * half.x, at.y * half.y);
            Pin p;
            p.base = BoxPoint(transform, base);
            p.end = BoxPoint(transform, base + outward * kStub);
            p.out = Normalized(p.end - p.base);
            return p;
        };
        for (int i = 0; i < count; ++i) {
            geometry.inputs.push_back(placedPin(piece.inputPositions, i, -1.0, count));
        }
        const int outputs = OutputPins(piece);
        for (int i = 0; i < outputs; ++i) {
            geometry.outputs.push_back(placedPin(piece.outputPositions, i, 1.0, outputs));
        }
        geometry.body = {BoxPoint(transform, pxPoint(-half.x, -half.y)), BoxPoint(transform, pxPoint(half.x, -half.y)),
                         BoxPoint(transform, pxPoint(half.x, half.y)), BoxPoint(transform, pxPoint(-half.x, half.y))};
        return geometry;
    }

    if (piece.kind == PieceKind::Splitter) {
        // Like a relay's, its own space scales with its transform. Channel 0 runs left to right, channel 1
        // top to bottom.
        const double r = kSplitterRadius;
        const auto pin = [&](pxPoint direction) {
            Pin p;
            p.base = BoxPoint(transform, pxPoint(direction.x * r, direction.y * r));
            p.end = BoxPoint(transform, pxPoint(direction.x * (r + kStub), direction.y * (r + kStub)));
            p.out = Normalized(p.end - p.base);
            return p;
        };
        geometry.inputs = {pin(pxPoint(-1.0, 0.0)), pin(pxPoint(0.0, -1.0))};
        geometry.outputs = {pin(pxPoint(1.0, 0.0)), pin(pxPoint(0.0, 1.0))};
        geometry.body = {BoxPoint(transform, pxPoint(-r, -r)), BoxPoint(transform, pxPoint(r, -r)),
                         BoxPoint(transform, pxPoint(r, r)), BoxPoint(transform, pxPoint(-r, r))};
        return geometry;
    }

    if (piece.kind == PieceKind::Relay) {
        // A relay's own space is a box's: scaled with its transform, so it shrinks inside a chip.
        const auto pin = [&](double side) {
            Pin p;
            p.base = BoxPoint(transform, pxPoint(side * kRelayRadius, 0.0));
            p.end = BoxPoint(transform, pxPoint(side * (kRelayRadius + kStub), 0.0));
            p.out = Normalized(p.end - p.base);
            return p;
        };
        geometry.inputs.push_back(pin(-1.0));
        geometry.outputs.push_back(pin(1.0));
        const double r = kRelayRadius;
        geometry.body = {BoxPoint(transform, pxPoint(-r, -r)), BoxPoint(transform, pxPoint(r, -r)),
                         BoxPoint(transform, pxPoint(r, r)), BoxPoint(transform, pxPoint(-r, r))};
        return geometry;
    }

    const GateShape* shape = FindGateShape(SpriteName(piece, false));
    if (shape == nullptr) {
        return geometry;
    }
    const pixie::Sprite sprite = PieceSprite();
    const auto at = [&](pxPoint uv) { return pixie::SpritePoint(sprite, transform, SpritePixels(), uv); };
    // The stub scales with the piece: kStub long at its usual size, shorter inside a chip.
    const double stub = kStub * std::abs(transform.scale.y) * kSpritePixels / kPieceSize;
    const auto pin = [&](pxPoint anchor, int side) {
        const pxPoint normal = SideNormal(side);
        Pin p;
        p.base = at(anchor);
        p.out = Normalized(at(pxPoint(anchor.x + normal.x * 0.01, anchor.y + normal.y * 0.01)) - p.base);
        p.end = p.base + p.out * stub;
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
    if (piece.kind == PieceKind::Relay || piece.kind == PieceKind::Splitter) {
        const pxPoint local = BoxLocal(transform, point);
        const double radius = piece.kind == PieceKind::Relay ? kRelayRadius : kSplitterRadius;
        return std::hypot(local.x, local.y) <= radius + 2.0;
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
    const double scale = kind == PieceKind::Relay || kind == PieceKind::Splitter || IsBox(kind) ? 1.0 : kPieceSize / kSpritePixels;
    entity.Add<pixie::Transform2D>(pixie::Transform2D{at, 0.0, pxVec2(scale, scale)});
    Piece& piece = entity.Add<Piece>();
    piece.kind = kind;
    piece.inputs = InputCount(kind, kind == PieceKind::Probe                                ? 4
                                    : kind == PieceKind::Pack || kind == PieceKind::Unpack ? 8
                                    : kind == PieceKind::Display8                          ? 56
                                                                                           : 2);
    entity.Add<PieceState>();
    if (kind == PieceKind::In) {
        piece.on = false;
    }
    if (kind == PieceKind::Relay) {
        entity.Add<pixie::Shape>(pixie::Shape{pixie::ShapeKind::Circle, pxVec2(kRelayRadius, kRelayRadius), kLow});
    } else if (kind == PieceKind::Splitter) {
        entity.Add<pixie::Shape>(pixie::Shape{pixie::ShapeKind::Ring, pxVec2(kSplitterRadius, kSplitterRadius), kBody});
    } else if (!IsBox(kind)) {
        entity.Add<pixie::Sprite>();
    }
    UpdateLook(entity, false);
    pixie::AddToScene(entity);
    return entity;
}

bool PressPinpad(pixie::Entity pinpad, int key) {
    // Just loaded, it has no state yet: it gets it now, to evaluate as new.
    auto* state = pinpad.TryGet<PieceState>();
    if (state == nullptr) {
        state = &pinpad.Add<PieceState>();
    }
    if (state->presses.size() >= 32) return false;
    state->presses.push_back(key);
    return true;
}

void HoldButton(pixie::Entity button, bool down) {
    auto* state = button.TryGet<PieceState>();
    if (state == nullptr) {
        return;
    }
    state->held = down;
    if (down) {
        state->level = true;
        state->elapsed = 0.0;
        MarkPieceDirty(button);
    }
}

void UpdateLook(pixie::Entity entity, bool lit) {
    const Piece& piece = entity.Get<Piece>();
    if (auto* shape = entity.TryGet<pixie::Shape>(); shape != nullptr && piece.kind == PieceKind::Relay) {
        shape->color = lit ? kHigh : kLow;
    }
    if (auto* sprite = entity.TryGet<pixie::Sprite>(); sprite != nullptr && piece.kind != PieceKind::Relay &&
                                                        piece.kind != PieceKind::Splitter) {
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
        .Tooltip("How many inputs a gate has (1 to 4), or a probe (1 to 8); NOT, BUF, the lamp, the relay, and the "
                 "ports have one, a power source, a clock, and a button none, a chip one per input port inside it.")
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
        .Range(0.0, 64.0, 1.0)
        .Field<&Piece::value>("value")
        .Tooltip("A keypad's pressed key, 0 to 9; -1 for none.")
        .Range(-1.0, 9.0, 1.0)
        .Field<&Piece::width>("width")
        .Tooltip("A chip's box width, made to follow its content's shape; 0 for the usual.")
        .Range(0.0, 8192.0)
        .Field<&Piece::height>("height")
        .Tooltip("A device's box height, made to hold its face; 0 for its pins' height alone.")
        .Range(0.0, 8192.0)
        .Field<&Piece::inputPositions>("inputPositions")
        .Field<&Piece::outputPositions>("outputPositions")
        .Field<&Piece::portOrder>("portOrder");
}
