#include "Sandbox.hpp"

#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace {

constexpr std::string_view kFont = "assets/inter-regular.ttf";
constexpr double kSlot = 48.0;
constexpr double kSlotGap = 6.0;
constexpr double kHotbarMargin = 12.0;
constexpr double kDragPixels = 4.0;
constexpr double kMessageSeconds = 4.0;

constexpr pxColorRgba kSelected{120, 190, 255};
constexpr pxColorRgba kPanel{16, 20, 32, 225};
constexpr pxColorRgba kRefused{235, 90, 80};
constexpr pxColorRgba kDim{58, 64, 80};

// A filled dot on the screen layer, drawn as a path a hair long, whose round ends make a disc: the
// canvas draws its shapes kind by kind, rectangles after discs, so a disc there would lie under the
// slot behind it; paths come after every shape.
void ScreenDot(pixie::ScreenCanvas& screen, pxPoint at, double radius, pxColorRgba color) {
    const std::array points = {pxPoint(at.x - 0.01, at.y), pxPoint(at.x + 0.01, at.y)};
    screen.Path(points, radius * 2.0, color, color, 0.0);
}

double Distance(pxPoint a, pxPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// A straight line as a quad, `width` wide, in world units.
void Line(pixie::ShapeRenderer& shapes, pxPoint a, pxPoint b, double width, pxColorRgba color) {
    const double length = Distance(a, b);
    if (length <= 0.0) {
        return;
    }
    pixie::ShapeInstance instance;
    instance.position = pxPointf(static_cast<float>((a.x + b.x) * 0.5), static_cast<float>((a.y + b.y) * 0.5));
    instance.rotation = static_cast<float>(std::atan2(b.y - a.y, b.x - a.x));
    instance.scale = {static_cast<float>(length * 0.5 + width * 0.5), static_cast<float>(width * 0.5)};
    instance.color = color;
    shapes.Submit(pixie::ShapeKind::Quad, instance);
}

void Disc(pixie::ShapeRenderer& shapes, pixie::ShapeKind kind, pxPoint at, double radius, pxColorRgba color) {
    pixie::ShapeInstance instance;
    instance.position = pxPointf(static_cast<float>(at.x), static_cast<float>(at.y));
    instance.scale = {static_cast<float>(radius), static_cast<float>(radius)};
    instance.color = color;
    shapes.Submit(kind, instance);
}

bool SamePin(const std::optional<PinRef>& a, const PinRef& b) {
    return a && a->piece.Id() == b.piece.Id() && a->output == b.output && a->index == b.index;
}

std::optional<int> SlotAt(pxPoint cursor) {
    for (int i = 0; i < kPieceKindCount; ++i) {
        const pxRect r = Sandbox::SlotRect(i);
        if (cursor.x >= r.x && cursor.x <= r.x + r.width && cursor.y >= r.y && cursor.y <= r.y + r.height) {
            return i;
        }
    }
    return std::nullopt;
}

bool OverHotbar(pxPoint cursor) {
    const pxRect last = Sandbox::SlotRect(kPieceKindCount - 1);
    return cursor.x <= last.x + last.width + kHotbarMargin && cursor.y <= last.y + last.height + kHotbarMargin;
}

} // namespace

pxRect Sandbox::SlotRect(int index) {
    return pxRect(kHotbarMargin, kHotbarMargin + index * (kSlot + kSlotGap), kSlot, kSlot);
}

pxPoint Sandbox::Snap(pxPoint world) {
    return pxPoint(std::round(world.x / kGrid) * kGrid, std::round(world.y / kGrid) * kGrid);
}

void Sandbox::Reset() {
    selection_.clear();
    wiringFrom_ = {};
    bends_.clear();
    pressed_ = {};
    pressPositions_.clear();
    dragging_ = false;
    message_.clear();
}

std::vector<pixie::Entity> Sandbox::Selection(pixie::World& world) const {
    std::vector<pixie::Entity> alive;
    for (const entt::entity id : selection_) {
        if (world.Registry().valid(id) && world.Registry().all_of<Piece>(id)) {
            alive.push_back(world.Wrap(id));
        }
    }
    return alive;
}

void Sandbox::Say(pixie::World& world, std::string message) {
    message_ = std::move(message);
    messageUntil_ = world.Elapsed() + kMessageSeconds;
}

void Sandbox::LampLit(pixie::World& world) {
    Say(world, "A lamp is lit! The sandbox goes on: keep building.");
}

void Sandbox::ChooseTool(PieceKind kind) {
    tool_ = tool_ == kind ? std::nullopt : std::optional<PieceKind>(kind);
    CancelWiring();
}

void Sandbox::CancelWiring() {
    wiringFrom_ = {};
    bends_.clear();
}

std::optional<PinRef> Sandbox::PinAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    std::optional<PinRef> best;
    double nearest = kPinReach;
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            const PieceGeometry geometry = GeometryOf(piece, transform);
            const auto consider = [&](const Pin& pin, bool output, int index) {
                const double d = Distance(camera.WorldToScreen(pin.end), cursor);
                if (d <= nearest) {
                    nearest = d;
                    best = PinRef{entity, output, index};
                }
            };
            if (geometry.output) {
                consider(*geometry.output, true, 0);
            }
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                consider(geometry.inputs[i], false, static_cast<int>(i));
            }
        });
    return best;
}

pixie::Entity Sandbox::PieceAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    const pxPoint at = camera.ScreenToWorld(cursor);
    pixie::Entity found;
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (BodyContains(piece, transform, at)) {
                found = entity;
            }
        });
    return found;
}

bool Sandbox::Accepts(pixie::World& world, const PinRef& input) {
    if (!IsWiring() || input.output) {
        return false;
    }
    const auto from = GeometryOf(wiringFrom_);
    const auto to = GeometryOf(input.piece);
    if (!from || !from->output || !to || static_cast<std::size_t>(input.index) >= to->inputs.size()) {
        return false;
    }
    const std::vector<pxPoint> route = RouteWire(*from->output, bends_, to->inputs[static_cast<std::size_t>(input.index)]);
    return CheckWire(world, wiringFrom_, input.piece, input.index, route) == WireProblem::None;
}

std::optional<PinRef> Sandbox::SnapTarget(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    std::optional<PinRef> best;
    double nearest = kSnapReach;
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            const PieceGeometry geometry = GeometryOf(piece, transform);
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                const double d = Distance(camera.WorldToScreen(geometry.inputs[i].end), cursor);
                if (d <= nearest) {
                    const PinRef pin{entity, false, static_cast<int>(i)};
                    if (Accepts(world, pin)) {
                        nearest = d;
                        best = pin;
                    }
                }
            }
        });
    return best;
}

std::vector<pxPoint> Sandbox::Preview(pixie::World&, const pixie::Camera2D& camera, const std::optional<PinRef>& target) const {
    const auto from = GeometryOf(wiringFrom_);
    if (!from || !from->output) {
        return {};
    }
    if (target) {
        if (const auto to = GeometryOf(target->piece); to && static_cast<std::size_t>(target->index) < to->inputs.size()) {
            return RouteWire(*from->output, bends_, to->inputs[static_cast<std::size_t>(target->index)]);
        }
    }
    return RouteToPoint(*from->output, bends_, camera.ScreenToWorld(cursor_));
}

void Sandbox::Update(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input) {
    cursor_ = input.Cursor();
    if (!message_.empty() && world.Elapsed() > messageUntil_) {
        message_.clear();
    }
    if (IsWiring() && !GeometryOf(wiringFrom_)) {
        CancelWiring();
    }
    Keys(world, input);
    if (input.WasPressed(pixie::MouseButton::Right)) {
        if (IsWiring()) {
            CancelWiring();
        } else {
            tool_.reset();
        }
    }
    if (input.WasPressed(pixie::MouseButton::Left)) {
        Press(world, camera, input);
    }
    if (pressed_.IsAlive() && input.IsDown(pixie::MouseButton::Left)) {
        Drag(world, camera, cursor_);
    }
    if (input.WasReleased(pixie::MouseButton::Left)) {
        Release(world, camera, cursor_);
    }
}

void Sandbox::Keys(pixie::World& world, const pixie::Input& input) {
    static constexpr std::array kNumbers = {pixie::Key::Num1, pixie::Key::Num2, pixie::Key::Num3, pixie::Key::Num4, pixie::Key::Num5,
                                            pixie::Key::Num6, pixie::Key::Num7, pixie::Key::Num8, pixie::Key::Num9};
    for (std::size_t i = 0; i < kNumbers.size(); ++i) {
        if (input.WasPressed(kNumbers[i])) {
            ChooseTool(kHotbar[i]);
        }
    }
    if (input.WasPressed(pixie::Key::Escape)) {
        if (IsWiring()) {
            CancelWiring();
        } else if (tool_) {
            tool_.reset();
        } else {
            selection_.clear();
        }
    }
    if (IsWiring()) {
        return;
    }
    const std::vector<pixie::Entity> selected = Selection(world);
    if (input.WasPressed(pixie::Key::R) || input.WasPressed(pixie::Key::F)) {
        const bool turn = input.WasPressed(pixie::Key::R);
        for (pixie::Entity piece : selected) {
            auto& transform = piece.Get<pixie::Transform2D>();
            if (turn) {
                transform.rotation = std::remainder(transform.rotation + std::numbers::pi / 2.0, 2.0 * std::numbers::pi);
            } else {
                transform.scale.x = -transform.scale.x;
            }
            world.ResetInterpolation(piece);
            RouteWiresOf(world, piece);
        }
    }
    if (input.WasPressed(pixie::Key::Delete)) {
        for (pixie::Entity piece : selected) {
            RemovePiece(world, piece);
        }
        selection_.clear();
    }
    const bool more = input.WasPressed(pixie::Key::Equal);
    const bool fewer = input.WasPressed(pixie::Key::Minus);
    if (more || fewer) {
        for (pixie::Entity piece : selected) {
            Piece& p = piece.Get<Piece>();
            const int before = InputCount(p.kind, p.inputs);
            p.inputs = InputCount(p.kind, before + (more ? 1 : -1));
            if (p.inputs < before) {
                RemoveWiresFrom(world, piece, p.inputs);
            }
            if (auto* state = piece.TryGet<PieceState>()) {
                state->dirty = true;
            }
            RouteWiresOf(world, piece);
        }
    }
}

void Sandbox::Press(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input) {
    if (const auto slot = SlotAt(cursor_)) {
        ChooseTool(kHotbar[static_cast<std::size_t>(*slot)]);
        return;
    }
    if (OverHotbar(cursor_)) {
        return;
    }
    const std::optional<PinRef> pin = PinAt(world, camera, cursor_);
    if (IsWiring()) {
        // The input right under the cursor first, so a taken one says so instead of snapping to its
        // neighbour; then a valid one near it.
        if (pin && !pin->output) {
            Finish(world, *pin);
        } else if (const auto target = SnapTarget(world, camera, cursor_)) {
            Finish(world, *target);
        } else if (pin && pin->output) {
            Say(world, "A wire ends at an input: a ring, not a dot.");
        } else {
            bends_.push_back(Snap(camera.ScreenToWorld(cursor_)));
        }
        return;
    }
    if (pin) {
        if (pin->output) {
            wiringFrom_ = pin->piece;
            bends_.clear();
            tool_.reset();
        } else {
            Say(world, std::string(Explain(WireProblem::FromInput)));
        }
        return;
    }
    if (pixie::Entity piece = PieceAt(world, camera, cursor_)) {
        const bool shift = input.IsDown(pixie::Key::LeftShift) || input.IsDown(pixie::Key::RightShift);
        const bool selected = std::find(selection_.begin(), selection_.end(), piece.Id()) != selection_.end();
        if (shift && selected) {
            std::erase(selection_, piece.Id());
            return;
        }
        if (!selected) {
            if (!shift) {
                selection_.clear();
            }
            selection_.push_back(piece.Id());
        }
        pressed_ = piece;
        pressCursor_ = cursor_;
        dragging_ = false;
        pressPositions_.clear();
        for (const pixie::Entity s : Selection(world)) {
            pressPositions_.push_back(s.Get<pixie::Transform2D>().position);
        }
        return;
    }
    if (tool_) {
        pixie::Entity placed = CreatePiece(world, *tool_, Snap(camera.ScreenToWorld(cursor_)));
        selection_ = {placed.Id()};
        return;
    }
    selection_.clear();
}

void Sandbox::Finish(pixie::World& world, const PinRef& target) {
    const auto from = GeometryOf(wiringFrom_);
    const auto to = GeometryOf(target.piece);
    if (!from || !from->output || !to) {
        CancelWiring();
        return;
    }
    if (static_cast<std::size_t>(target.index) >= to->inputs.size()) {
        Say(world, std::string(Explain(WireProblem::NoSuchInput)));
        return;
    }
    const std::vector<pxPoint> route = RouteWire(*from->output, bends_, to->inputs[static_cast<std::size_t>(target.index)]);
    const WireProblem problem = CheckWire(world, wiringFrom_, target.piece, target.index, route);
    if (problem != WireProblem::None) {
        Say(world, std::string(Explain(problem)));
        return;
    }
    CreateWire(world, wiringFrom_, target.piece, target.index, bends_);
    CancelWiring();
}

void Sandbox::Drag(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    if (!dragging_ && Distance(cursor, pressCursor_) < kDragPixels) {
        return;
    }
    dragging_ = true;
    const pxVec2 moved = camera.ScreenToWorld(cursor) - camera.ScreenToWorld(pressCursor_);
    const std::vector<pixie::Entity> selected = Selection(world);
    for (std::size_t i = 0; i < selected.size() && i < pressPositions_.size(); ++i) {
        pixie::Entity piece = selected[i];
        auto& transform = piece.Get<pixie::Transform2D>();
        const pxPoint target = Snap(pressPositions_[i] + moved);
        if (target != transform.position) {
            transform.position = target;
            world.ResetInterpolation(piece);
            RouteWiresOf(world, piece);
        }
    }
}

void Sandbox::Release(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    if (pressed_.IsAlive() && !dragging_ && pressed_.Get<Piece>().kind == PieceKind::Power &&
        PieceAt(world, camera, cursor).Id() == pressed_.Id()) {
        Piece& source = pressed_.Get<Piece>();
        source.on = !source.on;
        UpdateLook(pressed_, false);
        if (auto* state = pressed_.TryGet<PieceState>()) {
            state->dirty = true;
        }
    }
    pressed_ = {};
    dragging_ = false;
    pressPositions_.clear();
}

void Sandbox::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    const double pixel = 1.0 / camera.Zoom();
    const std::optional<PinRef> hovered = IsWiring() ? SnapTarget(world, camera, cursor_) : PinAt(world, camera, cursor_);

    // Every piece's pins: a stub ending in a dot (the output) or a ring (an input).
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            const PieceGeometry geometry = GeometryOf(piece, transform);
            if (geometry.output) {
                const Pin& pin = *geometry.output;
                const bool hot = SamePin(hovered, PinRef{entity, true, 0});
                const pxColorRgba color = OutputOf(entity) ? kHigh : kBody;
                Line(shapes, pin.base, pin.end, 2.0, color);
                Disc(shapes, pixie::ShapeKind::Circle, pin.end, hot ? 6.0 : 3.5, hot ? pxColorRgba(255, 255, 255) : color);
            }
            const std::vector<bool> inputs = InputsOf(world, entity);
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                const Pin& pin = geometry.inputs[i];
                const PinRef ref{entity, false, static_cast<int>(i)};
                const bool hot = SamePin(hovered, ref);
                pxColorRgba color = i < inputs.size() && inputs[i] ? kHigh : kBody;
                double radius = 4.0;
                if (IsWiring()) {
                    const bool valid = Accepts(world, ref);
                    color = valid ? kHigh : kDim;
                    radius = valid ? 5.0 : 3.5;
                }
                if (hot) {
                    color = pxColorRgba(255, 255, 255);
                    radius = 6.5;
                }
                Line(shapes, pin.base, pin.end, 2.0, color);
                Disc(shapes, pixie::ShapeKind::Ring, pin.end, radius, color);
            }
        });

    // The selection's outlines.
    for (const pixie::Entity piece : Selection(world)) {
        const PieceGeometry geometry = GeometryOf(piece.Get<Piece>(), piece.Get<pixie::Transform2D>());
        for (std::size_t i = 0; i < geometry.body.size(); ++i) {
            Line(shapes, geometry.body[i], geometry.body[(i + 1) % geometry.body.size()], 2.0 * pixel, kSelected);
        }
    }

    // The wire being drawn, to the input it would end at or to the cursor; red where it may not go.
    if (IsWiring()) {
        const std::vector<pxPoint> route = Preview(world, camera, hovered);
        const bool crosses = !hovered && [&] {
            bool touched = false;
            world.Each<const Wire, const pixie::Path>([&](pixie::Entity, const Wire& wire, const pixie::Path& path) {
                touched = touched || (wire.from != wiringFrom_.Id() && PolylinesTouch(route, path.points));
            });
            return touched;
        }();
        const pxColorRgba color = crosses ? kRefused : pxColorRgba(255, 210, 74, 190);
        for (std::size_t i = 0; i + 1 < route.size(); ++i) {
            Line(shapes, route[i], route[i + 1], 3.0, color);
        }
        for (const pxPoint bend : bends_) {
            Disc(shapes, pixie::ShapeKind::Circle, bend, 3.0, color);
        }
    }
}

void Sandbox::DrawScreen(pixie::World& /*world*/, pixie::ScreenCanvas& screen) {
    const pixie::TextStyle label{kFont, 13.0, pxColorRgba(236, 238, 245)};
    const pixie::TextStyle small{kFont, 11.0, pxColorRgba(150, 158, 176)};
    const std::optional<int> hoveredSlot = SlotAt(cursor_);

    // The hotbar, on the left.
    const pxRect last = SlotRect(kPieceKindCount - 1);
    screen.Rect(pxPoint(kHotbarMargin - 6.0, kHotbarMargin - 6.0), pxVec2(kSlot + 12.0, last.y + last.height - kHotbarMargin + 12.0),
                kPanel);
    for (int i = 0; i < kPieceKindCount; ++i) {
        const PieceKind kind = kHotbar[static_cast<std::size_t>(i)];
        const pxRect r = SlotRect(i);
        const bool chosen = tool_ == kind;
        const bool hot = hoveredSlot == i;
        screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height),
                    chosen ? pxColorRgba(255, 210, 74, 90) : (hot ? pxColorRgba(60, 70, 96) : pxColorRgba(30, 36, 52)));
        if (kind == PieceKind::Relay) {
            ScreenDot(screen, pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5), 7.0, kBody);
        } else {
            screen.Sprite(IconImage(kind, 32), pxPoint(r.x + 8.0, r.y + 8.0), pxVec2(32.0, 32.0),
                          IsGate(kind) ? kBody : pxColorRgba(255, 255, 255));
        }
        if (i < 9) {
            screen.Text(std::format("{}", i + 1), pxPoint(r.x + 3.0, r.y + 1.0), small);
        }
    }
    if (hoveredSlot) {
        const PieceKind kind = kHotbar[static_cast<std::size_t>(*hoveredSlot)];
        const std::string name = std::string(DisplayName(kind)) + (*hoveredSlot < 9 ? std::format("  ({})", *hoveredSlot + 1) : "");
        const pxVec2 size = screen.MeasureText(name, label);
        const pxRect r = SlotRect(*hoveredSlot);
        const pxPoint at(r.x + r.width + 14.0, r.y + (r.height - size.y) * 0.5);
        screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
        screen.Text(name, at, label);
    }

    // The chosen piece under the cursor, faint, where a click would place it.
    if (tool_ && !OverHotbar(cursor_) && !IsWiring()) {
        const pxPoint world0 = screen.ScreenToWorld(cursor_);
        const pxPoint at = screen.WorldToScreen(Snap(world0));
        const double zoom = screen.WorldToScreen(pxPoint(1.0, 0.0)).x - screen.WorldToScreen(pxPoint(0.0, 0.0)).x;
        if (*tool_ == PieceKind::Relay) {
            ScreenDot(screen, at, kRelayRadius * zoom, pxColorRgba(222, 228, 240, 110));
        } else {
            Piece ghost;
            ghost.kind = *tool_;
            const double size = kPieceSize * zoom;
            screen.Sprite(WorldImage(ghost, false), pxPoint(at.x - size * 0.5, at.y - size * 0.5), pxVec2(size, size),
                          pxColorRgba(222, 228, 240, 110));
        }
    }

    // A message, then the keys, along the bottom.
    const pxVec2 view = screen.Size();
    if (!message_.empty()) {
        const pixie::TextStyle style{kFont, 16.0, pxColorRgba(255, 236, 170)};
        const pxVec2 size = screen.MeasureText(message_, style);
        const pxPoint at((view.x - size.x) * 0.5, view.y - 70.0);
        screen.Rect(pxPoint(at.x - 12.0, at.y - 8.0), pxVec2(size.x + 24.0, size.y + 16.0), kPanel);
        screen.Text(message_, at, style);
    }
    const std::string_view help =
        IsWiring() ? "Click empty space to bend the wire, a lit ring to end it; Esc or right click cancels."
                   : "1-9 or the bar: a piece, click to place  ·  click a dot, then a ring: a wire  ·  click a source to switch it  ·  "
                     "R turn  ·  F mirror  ·  +/- inputs  ·  Del remove";
    screen.Text(help, pxPoint(kHotbarMargin + kSlot + 24.0, view.y - 28.0), small);
}
