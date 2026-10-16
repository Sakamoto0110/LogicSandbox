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

// How far `p` lies from the segment from `a` to `b`.
double DistanceToSegment(pxPoint p, pxPoint a, pxPoint b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double length2 = dx * dx + dy * dy;
    const double t = length2 > 0.0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length2, 0.0, 1.0) : 0.0;
    return Distance(p, pxPoint(a.x + dx * t, a.y + dy * t));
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

constexpr std::array<Action, kActionCount> kActions = {Action::Delete, Action::Copy, Action::Paste, Action::Template, Action::Save,
                                                       Action::Load};

std::string_view ActionName(Action action) {
    switch (action) {
    case Action::Delete: return "Delete";
    case Action::Copy: return "Copy";
    case Action::Paste: return "Paste";
    case Action::Template: return "Template";
    case Action::Save: return "Save";
    case Action::Load: return "Load";
    }
    return "";
}

// What a button's hover says: its key, and what it does.
std::string_view ActionHint(Action action) {
    switch (action) {
    case Action::Delete: return "Del: the selected bend, or the selected wires and pieces";
    case Action::Copy: return "Ctrl + C: the selected pieces and the wires between them";
    case Action::Paste: return "Ctrl + V pastes at the cursor; the button, beside the copy";
    case Action::Template: return "T: the selected pieces as a template, under a name you type";
    case Action::Save: return "Ctrl + S: the whole circuit, replacing the last save";
    case Action::Load: return "Ctrl + O: the saved circuit, in place of this one";
    }
    return "";
}

std::optional<Action> ButtonAt(pxPoint cursor) {
    for (const Action action : kActions) {
        const pxRect r = Sandbox::ButtonRect(action);
        if (cursor.x >= r.x && cursor.x <= r.x + r.width && cursor.y >= r.y && cursor.y <= r.y + r.height) {
            return action;
        }
    }
    return std::nullopt;
}

bool OverToolbar(pxPoint cursor) {
    const pxRect first = Sandbox::ButtonRect(Action::Delete);
    const pxRect last = Sandbox::ButtonRect(Action::Load);
    return cursor.x >= first.x - kSlotGap && cursor.x <= last.x + last.width + kSlotGap && cursor.y <= last.y + last.height + kSlotGap;
}

} // namespace

pxRect Sandbox::SlotRect(int index) {
    return pxRect(kHotbarMargin, kHotbarMargin + index * (kSlot + kSlotGap), kSlot, kSlot);
}

pxRect Sandbox::ButtonRect(Action action) {
    constexpr double kButtonWidth = 72.0;
    constexpr double kButtonHeight = 28.0;
    const double left = kHotbarMargin + kSlot + 24.0;
    return pxRect(left + static_cast<int>(action) * (kButtonWidth + kSlotGap), kHotbarMargin, kButtonWidth, kButtonHeight);
}

pxPoint Sandbox::Snap(pxPoint world) {
    return pxPoint(std::round(world.x / kGrid) * kGrid, std::round(world.y / kGrid) * kGrid);
}

void Sandbox::Reset() {
    selection_.clear();
    bend_.reset();
    wiringFrom_ = {};
    bends_.clear();
    pressed_ = {};
    pressPositions_.clear();
    dragging_ = false;
    boxing_ = false;
    boxBase_.clear();
    command_.reset();
    naming_.reset();
    message_.clear();
}

const std::string& Sandbox::TypedName() const {
    static const std::string none;
    return naming_ ? *naming_ : none;
}

void Sandbox::TypeName(pixie::World& world, const pixie::Input& input) {
    if (input.WasPressed(pixie::Key::Escape)) {
        naming_.reset();
        Say(world, "No template made.");
        return;
    }
    if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::Key::KeypadEnter)) {
        if (naming_->empty()) {
            Say(world, "Type the template's name first.");
            return;
        }
        command_ = Command{Action::Template, std::nullopt, *naming_};
        naming_.reset();
        return;
    }
    if (input.WasPressed(pixie::Key::Backspace) && !naming_->empty()) {
        naming_->pop_back();
    }
    const bool shift = input.IsDown(pixie::Key::LeftShift) || input.IsDown(pixie::Key::RightShift);
    const auto type = [&](char c) {
        if (naming_->size() < kNameLength) {
            naming_->push_back(c);
        }
    };
    for (int key = static_cast<int>(pixie::Key::A); key <= static_cast<int>(pixie::Key::Z); ++key) {
        if (input.WasPressed(static_cast<pixie::Key>(key))) {
            type(static_cast<char>(shift ? key : key - 'A' + 'a'));
        }
    }
    for (int key = static_cast<int>(pixie::Key::Num0); key <= static_cast<int>(pixie::Key::Num9); ++key) {
        if (input.WasPressed(static_cast<pixie::Key>(key))) {
            type(static_cast<char>(key));
        }
    }
    if (input.WasPressed(pixie::Key::Space)) {
        type(' ');
    }
    if (input.WasPressed(pixie::Key::Minus)) {
        type('-');
    }
}

std::optional<Command> Sandbox::TakeCommand() {
    std::optional<Command> taken = command_;
    command_.reset();
    return taken;
}

void Sandbox::SelectOnly(std::span<const pixie::Entity> entities) {
    selection_.clear();
    bend_.reset();
    for (const pixie::Entity entity : entities) {
        selection_.push_back(entity.Id());
    }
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

std::vector<pixie::Entity> Sandbox::SelectedWires(pixie::World& world) const {
    std::vector<pixie::Entity> alive;
    for (const entt::entity id : selection_) {
        if (world.Registry().valid(id) && world.Registry().all_of<Wire>(id)) {
            alive.push_back(world.Wrap(id));
        }
    }
    return alive;
}

std::optional<BendRef> Sandbox::SelectedBend() const {
    if (!bend_ || !bend_->wire.IsAlive() || std::find(selection_.begin(), selection_.end(), bend_->wire.Id()) == selection_.end()) {
        return std::nullopt;
    }
    const auto* wire = bend_->wire.TryGet<Wire>();
    if (wire == nullptr || bend_->index >= wire->bends.size()) {
        return std::nullopt;
    }
    return bend_;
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

pixie::Entity Sandbox::WireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double nearest = kWireReach;
    world.Each<const Wire, const pixie::Path>([&](pixie::Entity entity, const Wire&, const pixie::Path& path) {
        for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
            const double d = DistanceToSegment(cursor, camera.WorldToScreen(path.points[i]), camera.WorldToScreen(path.points[i + 1]));
            if (d <= nearest) {
                nearest = d;
                found = entity;
            }
        }
    });
    return found;
}

std::optional<BendRef> Sandbox::BendAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) const {
    std::optional<BendRef> best;
    double nearest = kPinReach;
    for (const pixie::Entity wire : SelectedWires(world)) {
        const std::vector<pxPoint>& bends = wire.Get<Wire>().bends;
        for (std::size_t i = 0; i < bends.size(); ++i) {
            const double d = Distance(camera.WorldToScreen(bends[i]), cursor);
            if (d <= nearest) {
                nearest = d;
                best = BendRef{wire, i};
            }
        }
    }
    return best;
}

bool Sandbox::Select(entt::entity id, bool shift) {
    const bool selected = std::find(selection_.begin(), selection_.end(), id) != selection_.end();
    if (shift && selected) {
        std::erase(selection_, id);
        return false;
    }
    if (!selected) {
        if (!shift) {
            selection_.clear();
        }
        selection_.push_back(id);
    }
    return true;
}

void Sandbox::Unwire(pixie::World& world, const pixie::Camera2D& camera) {
    const std::optional<PinRef> pin = PinAt(world, camera, cursor_);
    if (!pin || pin->output) {
        return;
    }
    if (pixie::Entity wire = WireInto(world, pin->piece, pin->index)) {
        std::erase(selection_, wire.Id());
        RemoveWire(world, wire);
        Say(world, "Wire removed.");
    }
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
    Keys(world, camera, input);
    if (naming_) {
        return;
    }
    // A right click cancels the wire being drawn, else puts the chosen piece down, else removes the wire
    // into the input under the cursor.
    if (input.WasPressed(pixie::MouseButton::Right)) {
        if (IsWiring()) {
            CancelWiring();
        } else if (tool_) {
            tool_.reset();
        } else {
            Unwire(world, camera);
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

bool Sandbox::Enabled(pixie::World& world, Action action) const {
    switch (action) {
    case Action::Delete: return SelectedBend() || !Selection(world).empty() || !SelectedWires(world).empty();
    case Action::Copy:
    case Action::Template: return !Selection(world).empty();
    case Action::Paste: return !clipboard_.empty();
    case Action::Save:
    case Action::Load: return true;
    }
    return false;
}

void Sandbox::Act(pixie::World& world, Action action, std::optional<pxPoint> at) {
    if (action == Action::Delete) {
        if (Enabled(world, action)) {
            DeleteSelection(world);
        } else {
            Say(world, "Nothing is selected to delete.");
        }
        return;
    }
    if (action == Action::Template) {
        if (Enabled(world, action)) {
            naming_ = std::string();
        } else {
            Say(world, "Select pieces to make a template first.");
        }
        return;
    }
    command_ = Command{action, at, {}};
}

void Sandbox::DeleteSelection(pixie::World& world) {
    if (const std::optional<BendRef> bend = SelectedBend()) {
        RemoveBend(world, bend->wire, bend->index);
    } else {
        for (pixie::Entity wire : SelectedWires(world)) {
            RemoveWire(world, wire);
        }
        for (pixie::Entity piece : Selection(world)) {
            RemovePiece(world, piece);
        }
        selection_.clear();
    }
    bend_.reset();
}

void Sandbox::FinishBox(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    const pxPoint a = camera.ScreenToWorld(boxStart_);
    const pxPoint b = camera.ScreenToWorld(cursor);
    const double left = std::min(a.x, b.x);
    const double right = std::max(a.x, b.x);
    const double top = std::min(a.y, b.y);
    const double bottom = std::max(a.y, b.y);
    selection_ = boxBase_;
    const auto selected = [&](entt::entity id) { return std::find(selection_.begin(), selection_.end(), id) != selection_.end(); };
    world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity entity, const Piece&, const pixie::Transform2D& transform) {
        const pxPoint c = transform.position;
        if (c.x >= left && c.x <= right && c.y >= top && c.y <= bottom && !selected(entity.Id())) {
            selection_.push_back(entity.Id());
        }
    });
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (selected(wire.from) && selected(wire.to) && !selected(entity.Id())) {
            selection_.push_back(entity.Id());
        }
    });
}

void Sandbox::Keys(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input) {
    // While a template's name is typed, the keys are its letters.
    if (naming_) {
        TypeName(world, input);
        return;
    }
    // Ctrl + S saves and Ctrl + O loads, even while a wire is being drawn.
    const bool control = input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl);
    if (control && input.WasPressed(pixie::Key::S)) {
        Act(world, Action::Save, std::nullopt);
    } else if (control && input.WasPressed(pixie::Key::O)) {
        Act(world, Action::Load, std::nullopt);
    }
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
            bend_.reset();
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
        DeleteSelection(world);
        return;
    }
    if (!control && input.WasPressed(pixie::Key::T)) {
        Act(world, Action::Template, std::nullopt);
    }
    if (control && input.WasPressed(pixie::Key::C)) {
        Act(world, Action::Copy, std::nullopt);
    } else if (control && input.WasPressed(pixie::Key::V)) {
        Act(world, Action::Paste, camera.ScreenToWorld(cursor_));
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
    // The toolbar catches its clicks, buttons or not.
    if (const auto button = ButtonAt(cursor_)) {
        Act(world, *button, std::nullopt);
        return;
    }
    if (OverToolbar(cursor_)) {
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
    // A click on a selected wire's bend selects it; any other click forgets the selected bend.
    bend_ = pin ? std::nullopt : BendAt(world, camera, cursor_);
    if (bend_) {
        return;
    }
    const bool shift = input.IsDown(pixie::Key::LeftShift) || input.IsDown(pixie::Key::RightShift);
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
        if (!Select(piece.Id(), shift)) {
            return;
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
    if (pixie::Entity wire = WireAt(world, camera, cursor_)) {
        Select(wire.Id(), shift);
        return;
    }
    if (tool_) {
        pixie::Entity placed = CreatePiece(world, *tool_, Snap(camera.ScreenToWorld(cursor_)));
        selection_ = {placed.Id()};
        return;
    }
    // Empty space: a box starts here; a click without a drag only clears the selection.
    if (!shift) {
        selection_.clear();
    }
    boxing_ = true;
    boxStart_ = cursor_;
    boxBase_ = selection_;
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
    if (boxing_ && Distance(cursor, boxStart_) >= kDragPixels) {
        FinishBox(world, camera, cursor);
    }
    boxing_ = false;
    boxBase_.clear();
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

    // The selected wires, a line along their routes, and their bends: a ring each, the selected one
    // filled.
    const std::optional<BendRef> selectedBend = SelectedBend();
    for (const pixie::Entity wire : SelectedWires(world)) {
        if (const auto* path = wire.TryGet<pixie::Path>()) {
            for (std::size_t i = 0; i + 1 < path->points.size(); ++i) {
                Line(shapes, path->points[i], path->points[i + 1], 1.5 * pixel, kSelected);
            }
        }
        const std::vector<pxPoint>& bends = wire.Get<Wire>().bends;
        for (std::size_t i = 0; i < bends.size(); ++i) {
            const bool chosen = selectedBend && selectedBend->wire.Id() == wire.Id() && selectedBend->index == i;
            Disc(shapes, chosen ? pixie::ShapeKind::Circle : pixie::ShapeKind::Ring, bends[i], (chosen ? 6.0 : 5.0) * pixel,
                 chosen ? pxColorRgba(255, 255, 255) : kSelected);
        }
    }

    // The box being dragged: faintly filled, outlined.
    if (boxing_ && Distance(cursor_, boxStart_) >= kDragPixels) {
        const pxPoint a = camera.ScreenToWorld(boxStart_);
        const pxPoint b = camera.ScreenToWorld(cursor_);
        pixie::ShapeInstance fill;
        fill.position = pxPointf(static_cast<float>((a.x + b.x) * 0.5), static_cast<float>((a.y + b.y) * 0.5));
        fill.scale = {static_cast<float>(std::abs(b.x - a.x) * 0.5), static_cast<float>(std::abs(b.y - a.y) * 0.5)};
        fill.color = pxColorRgba(120, 190, 255, 36);
        shapes.Submit(pixie::ShapeKind::Quad, fill);
        const std::array corners = {a, pxPoint(b.x, a.y), b, pxPoint(a.x, b.y)};
        for (std::size_t i = 0; i < corners.size(); ++i) {
            Line(shapes, corners[i], corners[(i + 1) % corners.size()], 1.5 * pixel, kSelected);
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

void Sandbox::DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) {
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

    // The toolbar, along the top: dimmed buttons have nothing to act on; the hovered one says its key.
    const std::optional<Action> hoveredButton = ButtonAt(cursor_);
    const pxRect first = ButtonRect(Action::Delete);
    const pxRect end = ButtonRect(Action::Load);
    screen.Rect(pxPoint(first.x - 6.0, first.y - 6.0), pxVec2(end.x + end.width - first.x + 12.0, first.height + 12.0), kPanel);
    for (const Action action : kActions) {
        const pxRect r = ButtonRect(action);
        const bool enabled = Enabled(world, action);
        screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height),
                    hoveredButton == action && enabled ? pxColorRgba(60, 70, 96) : pxColorRgba(30, 36, 52));
        const pixie::TextStyle style{kFont, 13.0, enabled ? pxColorRgba(236, 238, 245) : kDim};
        const pxVec2 size = screen.MeasureText(ActionName(action), style);
        screen.Text(ActionName(action), pxPoint(r.x + (r.width - size.x) * 0.5, r.y + (r.height - size.y) * 0.5), style);
    }
    if (hoveredButton) {
        const std::string_view hint = ActionHint(*hoveredButton);
        const pxVec2 size = screen.MeasureText(hint, small);
        const pxRect r = ButtonRect(*hoveredButton);
        const pxPoint at(r.x, r.y + r.height + 12.0);
        screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
        screen.Text(hint, at, small);
    }

    // The chosen piece under the cursor, faint, where a click would place it.
    if (tool_ && !OverHotbar(cursor_) && !OverToolbar(cursor_) && !IsWiring()) {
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

    // The template's name being typed, in the middle of the view.
    if (naming_) {
        const pixie::TextStyle style{kFont, 16.0, pxColorRgba(236, 238, 245)};
        const std::string line = "Template name: " + *naming_ + "_";
        const std::string_view hint = "letters, digits, spaces, -  ·  Enter saves  ·  Esc cancels";
        const pxVec2 size = screen.MeasureText(line, style);
        const pxVec2 hintSize = screen.MeasureText(hint, small);
        const double width = std::max({size.x, hintSize.x, 320.0}) + 32.0;
        const pxPoint at((view.x - width) * 0.5, view.y * 0.5 - 40.0);
        screen.Rect(at, pxVec2(width, size.y + hintSize.y + 40.0), kPanel);
        screen.Text(line, pxPoint(at.x + 16.0, at.y + 14.0), style);
        screen.Text(hint, pxPoint(at.x + 16.0, at.y + 24.0 + size.y), small);
    }
    if (!message_.empty()) {
        const pixie::TextStyle style{kFont, 16.0, pxColorRgba(255, 236, 170)};
        const pxVec2 size = screen.MeasureText(message_, style);
        const pxPoint at((view.x - size.x) * 0.5, view.y - 90.0);
        screen.Rect(pxPoint(at.x - 12.0, at.y - 8.0), pxVec2(size.x + 24.0, size.y + 16.0), kPanel);
        screen.Text(message_, at, style);
    }
    const double helpX = kHotbarMargin + kSlot + 24.0;
    if (IsWiring()) {
        screen.Text("Click empty space to bend the wire, a lit ring to end it; Esc or right click cancels.", pxPoint(helpX, view.y - 28.0),
                    small);
    } else {
        screen.Text("1-9 or the bar: a piece, click to place  ·  click a dot, then a ring: a wire  ·  click a source to switch it  ·  "
                    "R turn  ·  F mirror  ·  +/- inputs  ·  T template  ·  Ctrl+S save  ·  Ctrl+O load",
                    pxPoint(helpX, view.y - 44.0), small);
        screen.Text("drag on empty space: box  ·  click a wire, then one of its bends  ·  Del remove  ·  Ctrl+C / Ctrl+V copy, paste  ·  "
                    "right click a wired ring: unwire",
                    pxPoint(helpX, view.y - 28.0), small);
    }
}
