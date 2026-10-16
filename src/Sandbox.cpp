#include "Sandbox.hpp"

#include "Chips.hpp"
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
#include <unordered_map>

namespace {

constexpr std::string_view kFont = "assets/inter-regular.ttf";
constexpr double kSlot = 40.0;
constexpr double kSlotGap = 5.0;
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

// How far what the game draws of a piece (its body, pins, and the labels beside a box's pins) reaches
// from its position, in world units.
double Reach(const Piece& piece, const pixie::Transform2D& transform) {
    const double scale = std::abs(transform.scale.x);
    if (IsBox(piece.kind)) {
        const pxVec2 half = BoxHalfSize(piece);
        return (std::hypot(half.x, half.y) + kStub + 48.0) * scale;
    }
    if (piece.kind == PieceKind::Relay) {
        return (kRelayRadius + kStub) * scale;
    }
    return kSpritePixels * 0.75 * scale;
}

// Whether a piece at `transform` can show in `view` (the part of the World on screen): what is off
// screen is not drawn.
bool InView(const pxRect& view, const Piece& piece, const pixie::Transform2D& transform) {
    const double reach = Reach(piece, transform);
    const pxPoint at = transform.position;
    return at.x + reach >= view.x && at.x - reach <= view.x + view.width && at.y + reach >= view.y &&
           at.y - reach <= view.y + view.height;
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
    for (int i = 0; i < Sandbox::kHotbarCount; ++i) {
        const pxRect r = Sandbox::SlotRect(i);
        if (cursor.x >= r.x && cursor.x <= r.x + r.width && cursor.y >= r.y && cursor.y <= r.y + r.height) {
            return i;
        }
    }
    return std::nullopt;
}

bool OverHotbar(pxPoint cursor) {
    const pxRect last = Sandbox::SlotRect(Sandbox::kHotbarCount - 1);
    return cursor.x <= last.x + last.width + kHotbarMargin && cursor.y <= last.y + last.height + kHotbarMargin;
}

constexpr std::array<Action, kActionCount> kActions = {Action::Delete, Action::Copy, Action::Paste, Action::Template,
                                                       Action::Explode, Action::New, Action::Save, Action::Load};

std::string_view ActionName(Action action) {
    switch (action) {
    case Action::Delete: return "Delete";
    case Action::Copy: return "Copy";
    case Action::Paste: return "Paste";
    case Action::Template: return "Template";
    case Action::Explode: return "Explode";
    case Action::New: return "New";
    case Action::Save: return "Save";
    case Action::Load: return "Load";
    case Action::Place: return "";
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
    case Action::Explode: return "X: the selected chips taken apart into loose pieces";
    case Action::New: return "Ctrl + N: an empty circuit; the one on screen goes, unsaved";
    case Action::Save: return "Ctrl + S: the selection, or the whole circuit, under a name, with every circuit inside it";
    case Action::Load: return "Ctrl + O: a saved circuit; a whole one replaces this one, a part is added";
    case Action::Place: return "";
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

pxRect Sandbox::MenuRowRect(int index) {
    const pxRect toolbar = ButtonRect(Action::Delete);
    return pxRect(toolbar.x, toolbar.y + toolbar.height + 18.0 + index * 26.0, 360.0, 24.0);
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
    menuOpen_ = false;
    message_.clear();
}

const std::string& Sandbox::TypedName() const {
    static const std::string none;
    return naming_ ? *naming_ : none;
}

void Sandbox::TypeName(pixie::World& world, const pixie::Input& input) {
    if (input.WasPressed(pixie::Key::Escape)) {
        naming_.reset();
        Say(world, labelling_ ? "The label stays as it was." : (namingSave_ ? "Not saved." : "No template made."));
        labelling_ = {};
        namingSave_ = false;
        return;
    }
    if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::Key::KeypadEnter)) {
        if (labelling_) {
            if (labelling_.IsAlive()) {
                labelling_.Get<Piece>().label = *naming_;
            }
            naming_.reset();
            labelling_ = {};
            return;
        }
        if (naming_->empty()) {
            Say(world, namingSave_ ? "Type the save's name first." : "Type the template's name first.");
            return;
        }
        if (namingSave_) {
            lastSave_ = *naming_;
            command_ = Command{Action::Save, std::nullopt, *naming_, {}, std::nullopt};
        } else {
            command_ = Command{Action::Template, std::nullopt, *naming_, {}, std::nullopt};
        }
        naming_.reset();
        namingSave_ = false;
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
    templateTool_.reset();
    menuOpen_ = false;
    CancelWiring();
}

void Sandbox::ChooseTemplate(std::size_t index) {
    menuOpen_ = false;
    if (index >= templates_.size()) {
        return;
    }
    templateTool_ = templateTool_ == index ? std::nullopt : std::optional<std::size_t>(index);
    tool_.reset();
    CancelWiring();
}

void Sandbox::DropTool() {
    tool_.reset();
    templateTool_.reset();
}

void Sandbox::PickSlot(int slot) {
    if (page_ == Page::Pieces) {
        if (slot >= 0 && slot < kHotbarCount) {
            ChooseTool(kHotbar[static_cast<std::size_t>(slot)]);
        }
    } else if (slot == kMenuSlot) {
        menuOpen_ = !(menuOpen_ && !loadMenu_);
        loadMenu_ = false;
    } else if (slot >= 0 && slot < kMenuSlot) {
        ChooseTemplate(static_cast<std::size_t>(slot));
    }
}

void Sandbox::SetTemplates(std::vector<TemplateInfo> templates) {
    templates_ = std::move(templates);
    if (templateTool_ && *templateTool_ >= templates_.size()) {
        templateTool_.reset();
    }
}

bool Sandbox::TakeTemplatesWanted() {
    const bool wanted = templatesWanted_;
    templatesWanted_ = false;
    return wanted;
}

bool Sandbox::TakeSavesWanted() {
    const bool wanted = savesWanted_;
    savesWanted_ = false;
    return wanted;
}

std::string Sandbox::SlotLabel(int slot) const {
    if (page_ == Page::Pieces) {
        if (slot < 0 || slot >= kHotbarCount) {
            return {};
        }
        return std::string(DisplayName(kHotbar[static_cast<std::size_t>(slot)])) + (slot < 9 ? std::format("  ({})", slot + 1) : "");
    }
    if (slot == kMenuSlot) {
        return "All templates  (0)";
    }
    if (slot < 0 || static_cast<std::size_t>(slot) >= templates_.size() || slot >= kMenuSlot) {
        return {};
    }
    const TemplateInfo& info = templates_[static_cast<std::size_t>(slot)];
    return std::format("{}: {} {}, {} {}  ({})", info.name, info.inputs, info.inputs == 1 ? "input" : "inputs", info.outputs,
                       info.outputs == 1 ? "output" : "outputs", slot + 1);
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
            if (entity.Has<Inside>()) {
                return;
            }
            for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
                consider(geometry.outputs[i], true, static_cast<int>(i));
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
            if (!entity.Has<Inside>() && BodyContains(piece, transform, at)) {
                found = entity;
            }
        });
    return found;
}

pixie::Entity Sandbox::WireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double nearest = kWireReach;
    world.Each<const Wire, const pixie::Path>([&](pixie::Entity entity, const Wire&, const pixie::Path& path) {
        if (entity.Has<Inside>()) {
            return;
        }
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
    const auto start = from ? from->Output(static_cast<std::size_t>(wiringPin_)) : std::nullopt;
    if (!start || !to || static_cast<std::size_t>(input.index) >= to->inputs.size()) {
        return false;
    }
    const std::vector<pxPoint> route = RouteWire(*start, bends_, to->inputs[static_cast<std::size_t>(input.index)]);
    return CheckWire(world, wiringFrom_, input.piece, input.index, route, {}, wiringPin_) == WireProblem::None;
}

std::optional<PinRef> Sandbox::SnapTarget(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    std::optional<PinRef> best;
    double nearest = kSnapReach;
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (entity.Has<Inside>()) {
                return;
            }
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
    const auto start = from ? from->Output(static_cast<std::size_t>(wiringPin_)) : std::nullopt;
    if (!start) {
        return {};
    }
    if (target) {
        if (const auto to = GeometryOf(target->piece); to && static_cast<std::size_t>(target->index) < to->inputs.size()) {
            return RouteWire(*start, bends_, to->inputs[static_cast<std::size_t>(target->index)]);
        }
    }
    return RouteToPoint(*start, bends_, camera.ScreenToWorld(cursor_));
}

void Sandbox::Update(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input) {
    cursor_ = input.Cursor();
    const pixie::FramebufferSize viewport = camera.Viewport();
    viewMiddle_ = camera.ScreenToWorld(pxPoint(viewport.width * 0.5, viewport.height * 0.5));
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
        } else if (menuOpen_) {
            menuOpen_ = false;
        } else if (HasTool()) {
            DropTool();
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
    case Action::Explode:
        return std::any_of(selection_.begin(), selection_.end(), [&](entt::entity id) {
            const auto* piece = world.Registry().valid(id) ? world.Registry().try_get<Piece>(id) : nullptr;
            return piece != nullptr && piece->kind == PieceKind::Chip;
        });
    case Action::Paste: return !clipboard_.empty();
    case Action::New:
    case Action::Save:
    case Action::Load: return true;
    case Action::Place: return templateTool_.has_value();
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
        // Refused before the name is asked for, so nothing is typed in vain.
        if (const std::string why = WhyNotTemplate(Selection(world)); !why.empty()) {
            Say(world, why);
        } else {
            naming_ = std::string();
            labelling_ = {};
        }
        return;
    }
    if (action == Action::Explode) {
        if (Enabled(world, action)) {
            ExplodeSelection(world);
        } else {
            Say(world, "Select a chip to explode first.");
        }
        return;
    }
    if (action == Action::Save) {
        // The selection, or the whole circuit, under a name; refused before the name is asked for.
        if (const std::string why = WhyNotSaved(world, Selection(world), "save"); !why.empty()) {
            Say(world, why);
        } else {
            naming_ = lastSave_;
            namingSave_ = true;
            labelling_ = {};
        }
        return;
    }
    if (action == Action::Load) {
        // The menu of saves; a part chosen there lands in the middle of the view.
        menuOpen_ = !(menuOpen_ && loadMenu_);
        loadMenu_ = true;
        savesWanted_ = menuOpen_;
        loadAt_ = viewMiddle_;
        return;
    }
    command_ = Command{action, at, {}, {}, std::nullopt};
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

bool Sandbox::Shown(pixie::Entity entity) {
    const auto* inside = entity.TryGet<Inside>();
    return inside == nullptr || inside->shown;
}

void Sandbox::ExplodeSelection(pixie::World& world) {
    std::vector<pixie::Entity> loose;
    int chips = 0;
    for (const pixie::Entity piece : Selection(world)) {
        if (piece.Get<Piece>().kind != PieceKind::Chip) {
            continue;
        }
        ++chips;
        for (const pixie::Entity out : ExplodeChip(world, piece)) {
            loose.push_back(out);
        }
    }
    SelectOnly(loose);
    Say(world, std::format("Exploded {} {} into {} pieces.", chips, chips == 1 ? "chip" : "chips", loose.size()));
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
        if (!entity.Has<Inside>() && c.x >= left && c.x <= right && c.y >= top && c.y <= bottom && !selected(entity.Id())) {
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
    } else if (control && input.WasPressed(pixie::Key::N)) {
        Act(world, Action::New, std::nullopt);
    }
    static constexpr std::array kNumbers = {pixie::Key::Num1, pixie::Key::Num2, pixie::Key::Num3, pixie::Key::Num4, pixie::Key::Num5,
                                            pixie::Key::Num6, pixie::Key::Num7, pixie::Key::Num8, pixie::Key::Num9};
    for (std::size_t i = 0; i < kNumbers.size(); ++i) {
        if (input.WasPressed(kNumbers[i])) {
            PickSlot(static_cast<int>(i));
        }
    }
    if (input.WasPressed(pixie::Key::Num0) && page_ == Page::Templates) {
        PickSlot(kMenuSlot);
    }
    // Tab switches the hotbar's page; showing the templates reads them again.
    if (input.WasPressed(pixie::Key::Tab)) {
        page_ = page_ == Page::Pieces ? Page::Templates : Page::Pieces;
        menuOpen_ = false;
        templatesWanted_ = page_ == Page::Templates;
    }
    if (input.WasPressed(pixie::Key::Escape)) {
        if (IsWiring()) {
            CancelWiring();
        } else if (menuOpen_) {
            menuOpen_ = false;
        } else if (HasTool()) {
            DropTool();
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
    if (!control && input.WasPressed(pixie::Key::X)) {
        Act(world, Action::Explode, std::nullopt);
    }
    if (!control && input.WasPressed(pixie::Key::L)) {
        if (selected.size() == 1) {
            labelling_ = selected.front();
            naming_ = labelling_.Get<Piece>().label;
        } else {
            Say(world, "Select one piece to label it.");
        }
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
            if (p.kind == PieceKind::Clock) {
                p.period = std::clamp(more ? p.period * 0.5 : p.period * 2.0, 1.0 / 16.0, 8.0);
                Say(world, std::format("Clock: {} s at 0, {} s at 1.", p.period, p.period));
                continue;
            }
            if (!IsGate(p.kind)) {
                continue;
            }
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
        PickSlot(*slot);
        return;
    }
    if (OverHotbar(cursor_)) {
        return;
    }
    // The open menu takes the click: a row chooses its template, or loads its save; anywhere else
    // closes it.
    if (menuOpen_) {
        menuOpen_ = false;
        const std::size_t rows = loadMenu_ ? saves_.size() : templates_.size();
        for (std::size_t i = 0; i < rows; ++i) {
            const pxRect r = MenuRowRect(static_cast<int>(i));
            if (cursor_.x >= r.x && cursor_.x <= r.x + r.width && cursor_.y >= r.y && cursor_.y <= r.y + r.height) {
                if (loadMenu_) {
                    command_ = Command{Action::Load, loadAt_, saves_[i].name, saves_[i].path, saves_[i]};
                } else {
                    ChooseTemplate(i);
                }
            }
        }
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
    std::optional<PinRef> pin = PinAt(world, camera, cursor_);
    // On a piece's body, the body wins over its pins, unless the cursor is right on a pin's end: on a
    // small box, the pins' reach covers it.
    if (pin && !IsWiring() && PieceAt(world, camera, cursor_)) {
        const auto geometry = GeometryOf(pin->piece);
        const auto& pins = pin->output ? geometry->outputs : geometry->inputs;
        if (Distance(camera.WorldToScreen(pins[static_cast<std::size_t>(pin->index)].end), cursor_) > kPinOnEnd) {
            pin.reset();
        }
    }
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
            wiringPin_ = pin->index;
            bends_.clear();
            DropTool();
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
    if (templateTool_) {
        command_ = Command{Action::Place, camera.ScreenToWorld(cursor_), templates_[*templateTool_].name, templates_[*templateTool_].path};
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
    const auto start = from ? from->Output(static_cast<std::size_t>(wiringPin_)) : std::nullopt;
    if (!start || !to) {
        CancelWiring();
        return;
    }
    if (static_cast<std::size_t>(target.index) >= to->inputs.size()) {
        Say(world, std::string(Explain(WireProblem::NoSuchInput)));
        return;
    }
    const std::vector<pxPoint> route = RouteWire(*start, bends_, to->inputs[static_cast<std::size_t>(target.index)]);
    const WireProblem problem = CheckWire(world, wiringFrom_, target.piece, target.index, route, {}, wiringPin_);
    if (problem != WireProblem::None) {
        Say(world, std::string(Explain(problem)));
        return;
    }
    CreateWire(world, wiringFrom_, target.piece, target.index, bends_, wiringPin_);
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
    const auto switches = [&](const Piece& piece) {
        return piece.kind == PieceKind::Power || piece.kind == PieceKind::Clock ||
               (piece.kind == PieceKind::In && !WireInto(world, pressed_, 0));
    };
    if (pressed_.IsAlive() && !dragging_ && switches(pressed_.Get<Piece>()) && PieceAt(world, camera, cursor).Id() == pressed_.Id()) {
        Piece& source = pressed_.Get<Piece>();
        source.on = !source.on;
        UpdateLook(pressed_, false);
        if (auto* state = pressed_.TryGet<PieceState>()) {
            state->dirty = true;
        }
        if (source.kind == PieceKind::Clock) {
            Say(world, source.on ? "The clock runs." : "The clock stops.");
        }
    }
    pressed_ = {};
    dragging_ = false;
    pressPositions_.clear();
}

void Sandbox::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    const double pixel = 1.0 / camera.Zoom();
    // What is off screen is not drawn.
    const pxRect view = camera.VisibleWorld();
    const std::optional<PinRef> hovered = IsWiring() ? SnapTarget(world, camera, cursor_) : PinAt(world, camera, cursor_);

    // The boxes the game draws (ports, clocks, chips), under the pins: a closed chip hides its content,
    // an open one shows it through.
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (!IsBox(piece.kind) || !Shown(entity) || !InView(view, piece, transform)) {
                return;
            }
            const pxVec2 half = BoxHalfSize(piece);
            const double size = std::abs(transform.scale.x);
            pixie::ShapeInstance body;
            body.position = pxPointf(static_cast<float>(transform.position.x), static_cast<float>(transform.position.y));
            body.rotation = static_cast<float>(transform.rotation);
            body.scale = {static_cast<float>(half.x * size), static_cast<float>(half.y * size)};
            const bool high = OutputOf(entity);
            switch (piece.kind) {
            case PieceKind::Chip: {
                body.color = ChipOpen(entity, camera.Zoom()) ? pxColorRgba(26, 31, 46, 70) : pxColorRgba(26, 31, 46, 255);
                break;
            }
            case PieceKind::Clock:
                body.color = pxColorRgba(40, 48, 66);
                break;
            default:
                body.color = high ? pxColorRgba(150, 120, 40) : pxColorRgba(40, 48, 66);
                break;
            }
            shapes.Submit(pixie::ShapeKind::Quad, body);
            const PieceGeometry geometry = GeometryOf(piece, transform);
            for (std::size_t i = 0; i < geometry.body.size(); ++i) {
                Line(shapes, geometry.body[i], geometry.body[(i + 1) % geometry.body.size()], 1.5 * std::max(size, pixel), kBody);
            }
            if (piece.kind == PieceKind::Clock) {
                Disc(shapes, pixie::ShapeKind::Circle, transform.position, 8.0 * size, high ? kHigh : kLow);
            }
        });

    // An open chip's pins reach the ports inside it: a line from each input pin to its port's left
    // side, and from each output port's right side to its pin, in the color of the signal it carries,
    // so a pin shows where it goes in. Each runs along its pin's row, past the pin's label, turns,
    // and runs along its port's row. The turns are fanned out so no two lines cross: pins and ports
    // are in the same order top to bottom, so the lines that go down turn the nearer the edge the
    // lower they start, and those that go up the farther.
    struct Link {
        pxPoint pin;
        pxPoint port;
        pxColorRgba color;
    };
    const auto fan = [&](const std::vector<Link>& links, double room, double margin, double width, bool upright) {
        int downs = 0;
        int ups = 0;
        for (const Link& link : links) {
            (link.port.y > link.pin.y ? downs : ups) += 1;
        }
        int down = 0;
        int up = 0;
        for (const Link& link : links) {
            if (!upright) {
                Line(shapes, link.pin, link.port, width, link.color);
                continue;
            }
            // From the edge, past the labels (0), to beside the port (1).
            const double u = link.port.y > link.pin.y ? static_cast<double>(downs - down++) / (downs + 1)
                                                      : static_cast<double>(++up) / (ups + 1);
            const double direction = link.port.x > link.pin.x ? 1.0 : -1.0;
            // A port close to the edge leaves less room for the label than it takes.
            const double from = link.pin.x + direction * std::min(room, 0.5 * std::abs(link.port.x - link.pin.x));
            const double to = link.port.x - direction * margin;
            const double x = from + (to - from) * u;
            Line(shapes, link.pin, pxPoint(x, link.pin.y), width, link.color);
            Line(shapes, pxPoint(x, link.pin.y), pxPoint(x, link.port.y), width, link.color);
            Line(shapes, pxPoint(x, link.port.y), link.port, width, link.color);
        }
    };
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (piece.kind != PieceKind::Chip || !Shown(entity) || !ChipOpen(entity, camera.Zoom()) ||
                !InView(view, piece, transform)) {
                return;
            }
            const PieceGeometry geometry = GeometryOf(piece, transform);
            const ChipPorts ports = PortsOf(world, entity);
            const std::vector<bool> inputs = InputsOf(world, entity);
            const double inner = std::abs(ContentTransform(entity).scale.x);
            const double width = std::max(2.0 * inner, 1.5 * pixel);
            const bool upright = std::abs(std::remainder(transform.rotation, 2.0 * std::numbers::pi)) < 1e-6;
            std::vector<Link> in;
            for (std::size_t i = 0; i < geometry.inputs.size() && i < ports.inputs.size(); ++i) {
                if (ports.inputs[i]) {
                    const PieceGeometry port = GeometryOf(ports.inputs[i].Get<Piece>(), ports.inputs[i].Get<pixie::Transform2D>());
                    const bool high = i < inputs.size() && inputs[i];
                    in.push_back({geometry.inputs[i].base, pxPoint::Lerp(port.body[0], port.body[3], 0.5), high ? kHigh : kLow});
                }
            }
            std::vector<Link> out;
            for (std::size_t i = 0; i < geometry.outputs.size() && i < ports.outputs.size(); ++i) {
                if (ports.outputs[i]) {
                    const PieceGeometry port = GeometryOf(ports.outputs[i].Get<Piece>(), ports.outputs[i].Get<pixie::Transform2D>());
                    out.push_back({geometry.outputs[i].base, pxPoint::Lerp(port.body[1], port.body[2], 0.5),
                                   OutputOf(entity, i) ? kHigh : kLow});
                }
            }
            // The pins' labels take about 36 view pixels beside the edge.
            fan(in, 36.0 * pixel, 6.0 * inner, width, upright);
            fan(out, 36.0 * pixel, 6.0 * inner, width, upright);
        });

    // What has arrived at every input, read once for the frame.
    std::unordered_map<entt::entity, std::vector<bool>> arrived;
    world.Each<const Wire, const WireState>([&](pixie::Entity, const Wire& wire, const WireState& state) {
        if (wire.toPin < 0) {
            return;
        }
        std::vector<bool>& values = arrived[wire.to];
        if (values.size() <= static_cast<std::size_t>(wire.toPin)) {
            values.resize(static_cast<std::size_t>(wire.toPin) + 1, false);
        }
        values[static_cast<std::size_t>(wire.toPin)] = state.arrived;
    });

    // Every shown piece's pins: a stub ending in a dot (an output) or a ring (an input). Those at the
    // top react to the cursor; those inside an open chip are drawn at its scale.
    world.Each<const Piece, const pixie::Transform2D>(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (!Shown(entity) || !InView(view, piece, transform)) {
                return;
            }
            const bool inner = entity.Has<Inside>();
            const double size = inner ? std::abs(transform.scale.x) * (IsBox(piece.kind) || piece.kind == PieceKind::Relay
                                                                             ? 1.0
                                                                             : kSpritePixels / kPieceSize)
                                      : 1.0;
            const PieceGeometry geometry = GeometryOf(piece, transform);
            for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
                const Pin& pin = geometry.outputs[i];
                const bool hot = !inner && SamePin(hovered, PinRef{entity, true, static_cast<int>(i)});
                const pxColorRgba color = OutputOf(entity, i) ? kHigh : kBody;
                Line(shapes, pin.base, pin.end, 2.0 * size, color);
                Disc(shapes, pixie::ShapeKind::Circle, pin.end, (hot ? 6.0 : 3.5) * size, hot ? pxColorRgba(255, 255, 255) : color);
            }
            static const std::vector<bool> none;
            const auto found = arrived.find(entity.Id());
            const std::vector<bool>& inputs = found != arrived.end() ? found->second : none;
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                const Pin& pin = geometry.inputs[i];
                const PinRef ref{entity, false, static_cast<int>(i)};
                const bool hot = !inner && SamePin(hovered, ref);
                pxColorRgba color = i < inputs.size() && inputs[i] ? kHigh : kBody;
                double radius = 4.0;
                if (IsWiring() && !inner) {
                    const bool valid = Accepts(world, ref);
                    color = valid ? kHigh : kDim;
                    radius = valid ? 5.0 : 3.5;
                }
                if (hot) {
                    color = pxColorRgba(255, 255, 255);
                    radius = 6.5;
                }
                Line(shapes, pin.base, pin.end, 2.0 * size, color);
                Disc(shapes, pixie::ShapeKind::Ring, pin.end, radius * size, color);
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
            world.Each<const Wire, const pixie::Path>([&](pixie::Entity other, const Wire& wire, const pixie::Path& path) {
                touched = touched || (!other.Has<Inside>() &&
                                      (wire.from != wiringFrom_.Id() || wire.fromPin != wiringPin_) && PolylinesTouch(route, path.points));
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

    // Labels in the World, under the interface: a chip's name and its pins' labels, and the labels of
    // ports, sources, lamps, and clocks, once they are large enough on screen to read.
    const double zoom = screen.WorldToScreen(pxPoint(1.0, 0.0)).x - screen.WorldToScreen(pxPoint(0.0, 0.0)).x;
    const pixie::TextStyle nameStyle{kFont, 12.0, kBody};
    const pixie::TextStyle pinStyle{kFont, 10.0, pxColorRgba(200, 206, 220)};
    // The part of the World on screen, a label's width wider: labels off screen are not drawn.
    const pxVec2 viewSize = screen.Size();
    const pxPoint topLeft = screen.ScreenToWorld(pxPoint(-120.0, -40.0));
    const pxPoint bottomRight = screen.ScreenToWorld(pxPoint(viewSize.x + 120.0, viewSize.y + 40.0));
    const pxRect onScreen(topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y);
    world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
        if (!Shown(entity) || !InView(onScreen, piece, transform)) {
            return;
        }
        const double scale = std::abs(transform.scale.x);
        if (piece.kind == PieceKind::Chip) {
            const pxVec2 half = BoxHalfSize(piece);
            const double height = 2.0 * half.y * scale * zoom;
            if (height < 18.0) {
                return;
            }
            const pxPoint center = screen.WorldToScreen(transform.position);
            const std::string name = entity.Has<Chip>() ? entity.Get<Chip>().name : piece.label;
            const pxVec2 size = screen.MeasureText(name, nameStyle);
            // Inside the top of a closed chip, above an open one.
            const double y = ChipOpen(entity, zoom) ? center.y - height * 0.5 - size.y - 4.0 : center.y - height * 0.5 + 4.0;
            screen.Text(name, pxPoint(center.x - size.x * 0.5, y), nameStyle);
            if (kPinPitch * scale * zoom < 12.0) {
                return;
            }
            const ChipPorts ports = PortsOf(world, entity);
            const PieceGeometry geometry = GeometryOf(piece, transform);
            for (std::size_t i = 0; i < geometry.inputs.size() && i < ports.inputs.size(); ++i) {
                const std::string& text = ports.inputs[i] ? ports.inputs[i].Get<Piece>().label : std::string();
                const pxPoint at = screen.WorldToScreen(geometry.inputs[i].base);
                const pxVec2 textSize = screen.MeasureText(text, pinStyle);
                screen.Text(text, pxPoint(at.x + 4.0, at.y - textSize.y * 0.5), pinStyle);
            }
            for (std::size_t i = 0; i < geometry.outputs.size() && i < ports.outputs.size(); ++i) {
                const std::string& text = ports.outputs[i] ? ports.outputs[i].Get<Piece>().label : std::string();
                const pxPoint at = screen.WorldToScreen(geometry.outputs[i].base);
                const pxVec2 textSize = screen.MeasureText(text, pinStyle);
                screen.Text(text, pxPoint(at.x - textSize.x - 4.0, at.y - textSize.y * 0.5), pinStyle);
            }
            return;
        }
        if (piece.label.empty()) {
            return;
        }
        // A piece's size on screen: a box's height, or a sprite's.
        const double tall = IsBox(piece.kind) ? 2.0 * BoxHalfSize(piece).y * scale * zoom
                                              : (piece.kind == PieceKind::Relay ? 2.0 * kRelayRadius * scale : kSpritePixels * scale) * zoom;
        if (tall < 12.0) {
            return;
        }
        const pxPoint center = screen.WorldToScreen(transform.position);
        const pxVec2 size = screen.MeasureText(piece.label, pinStyle);
        // Inside a port's box, which sits a pin's pitch from the next; under anything else.
        const bool port = piece.kind == PieceKind::In || piece.kind == PieceKind::Out;
        const double y = port ? center.y - size.y * 0.5 : center.y + tall * 0.5 + 3.0;
        screen.Text(piece.label, pxPoint(center.x - size.x * 0.5, y), pinStyle);
    });

    // The hotbar, on the left: the pieces, or the templates (Tab), with the page's name under it.
    const pxRect last = SlotRect(kHotbarCount - 1);
    screen.Rect(pxPoint(kHotbarMargin - 6.0, kHotbarMargin - 6.0), pxVec2(kSlot + 12.0, last.y + last.height - kHotbarMargin + 34.0),
                kPanel);
    const pxColorRgba slotColor(30, 36, 52);
    const pxColorRgba hotColor(60, 70, 96);
    const pxColorRgba chosenColor(255, 210, 74, 90);
    if (page_ == Page::Pieces) {
        for (int i = 0; i < kHotbarCount; ++i) {
            const PieceKind kind = kHotbar[static_cast<std::size_t>(i)];
            const pxRect r = SlotRect(i);
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), tool_ == kind ? chosenColor : (hoveredSlot == i ? hotColor : slotColor));
            if (kind == PieceKind::Relay) {
                ScreenDot(screen, pxPoint(r.x + r.width * 0.5, r.y + r.height * 0.5), 7.0, kBody);
            } else if (IsBox(kind)) {
                // Ports and the clock: a small box with its name.
                const std::string_view tag = kind == PieceKind::In ? "IN" : (kind == PieceKind::Out ? "OUT" : "CLK");
                screen.Rect(pxPoint(r.x + 6.0, r.y + 12.0), pxVec2(r.width - 12.0, r.height - 20.0), pxColorRgba(60, 70, 96));
                const pixie::TextStyle tagStyle{kFont, 10.0, kBody};
                const pxVec2 size = screen.MeasureText(tag, tagStyle);
                screen.Text(tag, pxPoint(r.x + (r.width - size.x) * 0.5, r.y + 12.0 + (r.height - 20.0 - size.y) * 0.5), tagStyle);
            } else {
                screen.Sprite(IconImage(kind, 32), pxPoint(r.x + 4.0, r.y + 4.0), pxVec2(32.0, 32.0),
                              IsGate(kind) ? kBody : pxColorRgba(255, 255, 255));
            }
            if (i < 9) {
                screen.Text(std::format("{}", i + 1), pxPoint(r.x + 3.0, r.y + 1.0), small);
            }
        }
    } else {
        // A template's slot shows the start of its name and its inputs and outputs; the tenth opens the
        // menu of all.
        const pixie::TextStyle tiny{kFont, 10.0, pxColorRgba(222, 228, 240)};
        for (int i = 0; i <= kMenuSlot; ++i) {
            const pxRect r = SlotRect(i);
            const bool filled = i == kMenuSlot || static_cast<std::size_t>(i) < templates_.size();
            const bool chosen = i == kMenuSlot ? menuOpen_ : templateTool_ == static_cast<std::size_t>(i);
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height),
                        chosen ? chosenColor : (hoveredSlot == i && filled ? hotColor : slotColor));
            screen.Text(std::format("{}", i == kMenuSlot ? 0 : i + 1), pxPoint(r.x + 3.0, r.y + 1.0), small);
            if (i == kMenuSlot) {
                const pxVec2 size = screen.MeasureText("...", label);
                screen.Text("...", pxPoint(r.x + (r.width - size.x) * 0.5, r.y + (r.height - size.y) * 0.5), label);
            } else if (filled) {
                const TemplateInfo& info = templates_[static_cast<std::size_t>(i)];
                const std::string shortName = info.name.substr(0, 6);
                const std::string pins = std::format("{}>{}", info.inputs, info.outputs);
                const pxVec2 nameSize = screen.MeasureText(shortName, tiny);
                const pxVec2 pinSize = screen.MeasureText(pins, small);
                screen.Text(shortName, pxPoint(r.x + (r.width - nameSize.x) * 0.5, r.y + 16.0), tiny);
                screen.Text(pins, pxPoint(r.x + (r.width - pinSize.x) * 0.5, r.y + 30.0), small);
            }
        }
        if (templates_.empty()) {
            const std::string_view none = "No templates yet: select pieces and press T.";
            const pxVec2 size = screen.MeasureText(none, small);
            const pxRect r = SlotRect(0);
            screen.Rect(pxPoint(r.x + r.width + 8.0, r.y + 8.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
            screen.Text(none, pxPoint(r.x + r.width + 14.0, r.y + 12.0), small);
        }
    }
    const std::string_view pageName = page_ == Page::Pieces ? "Pieces" : "Templates";
    screen.Text(pageName, pxPoint(kHotbarMargin, last.y + last.height + 4.0), small);
    if (hoveredSlot) {
        const std::string name = SlotLabel(*hoveredSlot);
        if (!name.empty()) {
            const pxVec2 size = screen.MeasureText(name, label);
            const pxRect r = SlotRect(*hoveredSlot);
            const pxPoint at(r.x + r.width + 14.0, r.y + (r.height - size.y) * 0.5);
            screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
            screen.Text(name, at, label);
        }
    }

    // The menu of saves, under the toolbar: each with what it is and holds.
    if (menuOpen_ && loadMenu_) {
        const pxRect first = MenuRowRect(0);
        const int rows = std::max(1, static_cast<int>(saves_.size()));
        screen.Rect(pxPoint(first.x - 6.0, first.y - 6.0), pxVec2(first.width + 12.0, rows * 26.0 + 10.0), kPanel);
        if (saves_.empty()) {
            screen.Text("No saves yet: Ctrl + S saves the circuit, or the selection.", pxPoint(first.x + 8.0, first.y + 4.0), small);
        }
        for (std::size_t i = 0; i < saves_.size(); ++i) {
            const pxRect r = MenuRowRect(static_cast<int>(i));
            const bool hot = cursor_.x >= r.x && cursor_.x <= r.x + r.width && cursor_.y >= r.y && cursor_.y <= r.y + r.height;
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), hot ? hotColor : slotColor);
            const SaveInfo& info = saves_[i];
            screen.Text(info.name, pxPoint(r.x + 8.0, r.y + 4.0), label);
            const std::string what = std::format("{}{}, {} pieces", info.whole ? "whole" : "part", info.bundle ? ", bundle" : "", info.pieces);
            const pxVec2 size = screen.MeasureText(what, small);
            screen.Text(what, pxPoint(r.x + r.width - size.x - 8.0, r.y + 6.0), small);
        }
    }

    // The menu of all templates, under the toolbar.
    if (menuOpen_ && !loadMenu_) {
        const pxRect first = MenuRowRect(0);
        const int rows = std::max(1, static_cast<int>(templates_.size()));
        screen.Rect(pxPoint(first.x - 6.0, first.y - 6.0), pxVec2(first.width + 12.0, rows * 26.0 + 10.0), kPanel);
        if (templates_.empty()) {
            screen.Text("No templates yet: select pieces and press T.", pxPoint(first.x + 8.0, first.y + 4.0), small);
        }
        for (std::size_t i = 0; i < templates_.size(); ++i) {
            const pxRect r = MenuRowRect(static_cast<int>(i));
            const bool hot = cursor_.x >= r.x && cursor_.x <= r.x + r.width && cursor_.y >= r.y && cursor_.y <= r.y + r.height;
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), templateTool_ == i ? chosenColor : (hot ? hotColor : slotColor));
            const TemplateInfo& info = templates_[i];
            screen.Text(info.name, pxPoint(r.x + 8.0, r.y + 4.0), label);
            const std::string pins = std::format("{} in, {} out", info.inputs, info.outputs);
            const pxVec2 size = screen.MeasureText(pins, small);
            screen.Text(pins, pxPoint(r.x + r.width - size.x - 8.0, r.y + 6.0), small);
        }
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

    // The chosen template's name beside the cursor, where a click would place it.
    if (templateTool_ && !OverHotbar(cursor_) && !OverToolbar(cursor_) && !IsWiring()) {
        screen.Text(templates_[*templateTool_].name, pxPoint(cursor_.x + 14.0, cursor_.y + 10.0), label);
    }

    // The chosen piece under the cursor, faint, where a click would place it.
    if (tool_ && !OverHotbar(cursor_) && !OverToolbar(cursor_) && !IsWiring()) {
        const pxPoint world0 = screen.ScreenToWorld(cursor_);
        const pxPoint at = screen.WorldToScreen(Snap(world0));
        if (*tool_ == PieceKind::Relay) {
            ScreenDot(screen, at, kRelayRadius * zoom, pxColorRgba(222, 228, 240, 110));
        } else if (IsBox(*tool_)) {
            Piece ghost;
            ghost.kind = *tool_;
            const pxVec2 half = BoxHalfSize(ghost) * zoom;
            screen.Rect(pxPoint(at.x - half.x, at.y - half.y), pxVec2(half.x * 2.0, half.y * 2.0), pxColorRgba(222, 228, 240, 70));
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
        const std::string line = (labelling_ ? "Label: " : (namingSave_ ? "Save as: " : "Template name: ")) + *naming_ + "_";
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
                    "R turn  ·  F mirror  ·  +/- inputs  ·  T template  ·  Tab templates page  ·  Ctrl+N new  ·  Ctrl+S save  ·  Ctrl+O load",
                    pxPoint(helpX, view.y - 44.0), small);
        screen.Text("drag on empty space: box  ·  click a wire, then a bend  ·  Del remove  ·  Ctrl+C / Ctrl+V  ·  L label  ·  X explode a "
                    "chip  ·  right click a wired ring: unwire  ·  zoom into a chip to see inside",
                    pxPoint(helpX, view.y - 28.0), small);
    }
}
