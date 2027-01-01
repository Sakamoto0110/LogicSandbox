#include "Sandbox.hpp"

#include "Chips.hpp"
#include "CircuitBoard.hpp"
#include "LessonPanel.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/runtime/Name.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/PathDrawing.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"
#include "pixie/runtime/UserData.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

namespace {

constexpr std::string_view kFont = "assets/inter-regular.ttf";
constexpr double kSlot = 32.0;
constexpr double kSlotGap = 3.0;
constexpr double kHotbarMargin = 12.0;
constexpr double kDragPixels = 4.0;
constexpr double kMessageSeconds = 4.0;

constexpr pxColorRgba kSelected{120, 190, 255};
constexpr pxColorRgba kPanel{16, 20, 32, 225};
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
    if (piece.kind == PieceKind::Splitter) {
        return (kSplitterRadius + kStub) * scale;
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

// A probe's waveforms across its box: for each input, along its pin's row, high a few units above the
// row and low a few below, the last kProbeSteps steps from left to right, the newest at the right edge.
void DrawTrace(pixie::ShapeRenderer& shapes, pixie::Entity probe, const Piece& piece, const pixie::Transform2D& transform, double width) {
    const auto* state = probe.TryGet<PieceState>();
    if (state == nullptr || state->trace.empty()) {
        return;
    }
    const pxVec2 half = BoxHalfSize(piece);
    const int inputs = InputCount(piece.kind, piece.inputs);
    const double left = -half.x + 8.0;
    const double span = 2.0 * half.x - 16.0;
    const std::size_t count = state->trace.size();
    const auto xOf = [&](std::size_t sample) {
        return left + span * static_cast<double>(kProbeSteps - count + sample) / static_cast<double>(kProbeSteps);
    };
    for (int input = 0; input < inputs; ++input) {
        const double row = (input - (inputs - 1) * 0.5) * kPinPitch;
        const auto yOf = [&](bool high) { return row + (high ? -6.0 : 6.0); };
        const auto bit = [&](std::size_t sample) { return ((state->trace[sample] >> input) & 1) != 0; };
        // Each run of one value a line, each change a step between them.
        std::size_t start = 0;
        for (std::size_t sample = 1; sample <= count; ++sample) {
            if (sample < count && bit(sample) == bit(start)) {
                continue;
            }
            const bool high = bit(start);
            const double end = sample < count ? xOf(sample) : left + span;
            Line(shapes, BoxPoint(transform, pxPoint(xOf(start), yOf(high))), BoxPoint(transform, pxPoint(end, yOf(high))), 1.5 * width,
                 high ? kHigh : kLow);
            if (sample < count) {
                Line(shapes, BoxPoint(transform, pxPoint(end, yOf(high))), BoxPoint(transform, pxPoint(end, yOf(!high))), 1.5 * width,
                     kDim);
            }
            start = sample;
        }
    }
}

// The part of a polyline from `from` to `to`, fractions of its length.
std::vector<pxPoint> PartOf(const std::vector<pxPoint>& points, double from, double to) {
    std::vector<pxPoint> part;
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        total += std::hypot(points[i + 1].x - points[i].x, points[i + 1].y - points[i].y);
    }
    if (total <= 0.0 || to <= from) {
        return part;
    }
    const double start = from * total;
    const double end = to * total;
    double walked = 0.0;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const pxPoint a = points[i];
        const pxPoint b = points[i + 1];
        const double length = std::hypot(b.x - a.x, b.y - a.y);
        const double lo = std::max(start, walked);
        const double hi = std::min(end, walked + length);
        if (length > 0.0 && lo < hi) {
            const auto at = [&](double d) { return pxPoint::Lerp(a, b, (d - walked) / length); };
            if (part.empty()) {
                part.push_back(at(lo));
            }
            part.push_back(at(hi));
        }
        walked += length;
    }
    return part;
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
    const pxRect bar = Sandbox::HotbarRect();
    return cursor.x <= bar.x + bar.width + kHotbarMargin && cursor.y <= bar.y + bar.height + kHotbarMargin;
}

void LabButton(pixie::ScreenCanvas& screen, pxRect rect, std::string_view text, pxPoint cursor, bool primary) {
    const bool hot = rect.Contains(cursor);
    const auto background = primary ? (hot ? pxColorRgba(131, 235, 207) : pxColorRgba(96, 207, 181))
                                    : (hot ? pxColorRgba(43, 65, 83) : pxColorRgba(30, 44, 60));
    screen.Rect({rect.x, rect.y}, {rect.width, rect.height}, background);
    const pixie::TextStyle style{kFont, 13, primary ? pxColorRgba(12, 33, 35) : pxColorRgba(216, 230, 241)};
    const auto size = screen.MeasureText(text, style);
    screen.Text(text, {rect.x + (rect.width - size.x) / 2, rect.y + (rect.height - size.y) / 2}, style);
}

constexpr std::array<Action, kActionCount> kActions = {Action::Delete, Action::Copy, Action::Paste, Action::Template,
                                                       Action::Explode, Action::New, Action::Save, Action::Load, Action::Build, Action::RevealAll};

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
    case Action::Build: return "Build chip";
    case Action::RevealAll: return "Open all";
    case Action::SaveChip: return "Save chip";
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
    case Action::Build: return "Draw a box to build a chip; while editing, finish and save the chip";
    case Action::RevealAll: return "Reveal or hide every chip recursively; this does not unlock or change its logic";
    case Action::SaveChip: return "Save the edited chip as a portable file";
    case Action::Place: return "";
    }
    return "";
}

std::optional<Action> ButtonAt(pxPoint cursor, double width) {
    for (const Action action : kActions) {
        const pxRect r = Sandbox::ButtonRect(action, width);
        if (cursor.x >= r.x && cursor.x <= r.x + r.width && cursor.y >= r.y && cursor.y <= r.y + r.height) {
            return action;
        }
    }
    return std::nullopt;
}

bool OverToolbar(pxPoint cursor, double width) {
    const pxRect first = Sandbox::ButtonRect(Action::Delete, width);
    const pxRect last = Sandbox::ButtonRect(Action::RevealAll, width);
    return cursor.x >= first.x - kSlotGap && cursor.x <= last.x + last.width + kSlotGap && cursor.y <= last.y + last.height + kSlotGap;
}

} // namespace

pxRect Sandbox::SlotRect(int index) {
    const int column = index / kHotbarRows;
    const int row = index % kHotbarRows;
    return pxRect(kHotbarMargin + column * (kSlot + kSlotGap), kHotbarMargin + row * (kSlot + kSlotGap), kSlot, kSlot);
}

pxRect Sandbox::HotbarRect() {
    const int columns = (kHotbarCount + kHotbarRows - 1) / kHotbarRows;
    return pxRect(kHotbarMargin, kHotbarMargin, columns * (kSlot + kSlotGap) - kSlotGap, kHotbarRows * (kSlot + kSlotGap) - kSlotGap);
}

pxRect Sandbox::ButtonRect(Action action, double viewWidth) {
    const int columns = viewWidth < 865 ? 5 : kActionCount;
    constexpr double kButtonHeight = 28.0;
    const pxRect bar = HotbarRect();
    const double left = bar.x + bar.width + 24.0;
    const double reserve = columns == 5 ? 178.0 : 12.0;
    const double gap = std::clamp((viewWidth - left - reserve) / columns, 47.0, 75.0);
    const int index = static_cast<int>(action);
    return pxRect(left + (index % columns) * gap, kHotbarMargin + (index / columns) * (kButtonHeight + kSlotGap),
                  gap - kSlotGap, kButtonHeight);
}

pxRect Sandbox::CatalogButton(pxVec2 view) {
    const auto bar = HotbarRect();
    if (view.y < 472) return {bar.x + bar.width + 24, 84, 78, 28};
    return {bar.x, bar.y + bar.height + 28, bar.width, 30};
}

pxRect Sandbox::WelcomeButton(pxVec2 view, bool example) {
    const double x = view.x * 0.5 - 32, y = view.y * 0.5;
    return {x + (example ? -158 : 6), y + 41, 152, 36};
}

bool Sandbox::ShowWelcome(pixie::World& world, pxVec2 view) const {
    return view.x >= 630 && view.y >= 390 && !panel_.NumberToolsVisible() && !HasTool() && !IsWiring() &&
        !menuOpen_ && !buildingChip_ && !boxing_ && !naming_ && !Viewing() && world.Registry().storage<Piece>().empty();
}

std::optional<pxRect> Sandbox::SaveRowRect(std::size_t index) const {
    return loadBrowser_.SaveRect(index);
}

pxRect Sandbox::ChipSaveButtonRect(int index, pxVec2 view) {
    return pxRect(view.x * 0.5 - 180.0 + index * 124.0, view.y * 0.5 + 8.0, 116.0, 32.0);
}

std::optional<Gear> Sandbox::LockOf(pixie::Entity chip, const pixie::Camera2D& camera) {
    auto gear = GearOf(chip, camera);
    if (gear) gear->at.x -= 2.0 * gear->radius + 8.0 / camera.Zoom();
    return gear;
}

std::optional<pxRect> Sandbox::ShelfRowRect(std::string_view shelf) const {
    if (shelf == "circuits") return loadBrowser_.GroupRect(LoadGroup::Circuits);
    if (shelf == "devices") return loadBrowser_.GroupRect(LoadGroup::Devices);
    if (shelf == "chips" || shelf == "templates") return loadBrowser_.GroupRect(LoadGroup::Chips);
    if (shelf == "packages" || shelf == "bundles") return loadBrowser_.GroupRect(LoadGroup::Packages);
    return std::nullopt;
}

pxRect Sandbox::MenuRowRect(int index) {
    const pxRect toolbar = ButtonRect(Action::Delete);
    // Under the toolbar and the numbers' panel.
    return pxRect(toolbar.x, toolbar.y + toolbar.height + 84.0 + index * 26.0, 360.0, 24.0);
}

namespace {

// A gear's radius on screen for a chip `tall` view pixels tall: none on a box too small for one.
double GearPixels(double tall) {
    const double radius = std::min(Sandbox::kGearPixels, tall / 5.0);
    return radius >= 4.0 ? radius : 0.0;
}

} // namespace

pxPoint Sandbox::Snap(pxPoint world) {
    return SnapToCircuitGrid(world);
}

void Sandbox::Reset() {
    catalog_.Close();
    lesson_ = nullptr;
    cpuRunning = false;
    DropTool();
    pieceMenu_.Close();
    selection_.clear();
    bend_.reset();
    wiringFrom_ = {};
    bends_.clear();
    pressed_ = {};
    pressPositions_.clear();
    pressWires_.clear();
    nodeWires_.clear();
    nodeBends_.clear();
    dragging_ = false;
    boxing_ = false;
    boxBase_.clear();
    command_.reset();
    naming_.reset();
    menuOpen_ = false;
    message_.clear();
    // A circuit built or loaded again is seen from the top, as the circuit was before going in.
    if (!cameras_.empty()) {
        framing_ = cameras_.front();
    }
    path_.clear();
    cameras_.clear();
    crumbs_.clear();
    buildingChip_ = namingChip_ = chipSaveChoice_ = resizingEditor_ = false;
    savingChip_ = movingWallPort_ = {};
}

std::vector<Sandbox::Turned> Sandbox::TakeTurned() {
    return std::exchange(turned_, {});
}

void Sandbox::AfterHistory(pixie::World& world) {
    auto path = path_;
    auto cameras = cameras_;
    auto selected = selection_;
    Reset();
    framing_.reset();
    std::size_t depth = 0;
    while (depth < path.size() && world.Registry().valid(path[depth]) && world.Registry().all_of<Chip>(path[depth])) ++depth;
    path.resize(depth); cameras.resize(depth);
    path_ = std::move(path); cameras_ = std::move(cameras);
    ViewChip(world, path_.empty() ? entt::null : path_.back());
    for (const auto id : selected)
        if (world.Registry().valid(id) && OnEditableLevel(world.Wrap(id))) selection_.push_back(id);
}

std::optional<Framing> Sandbox::TakeFraming() {
    std::optional<Framing> framing = framing_;
    framing_.reset();
    return framing;
}

void Sandbox::Enter(pixie::World& world, const pixie::Camera2D& camera, pixie::Entity chip) {
    // A chip's whole content, at full size or less, in the view clear of the hotbar on the left, the
    // panel and the trail on top, and the help at the bottom.
    const pixie::FramebufferSize view = camera.Viewport();
    const auto frame = [&](pixie::Entity of) {
        const auto editorBounds = ChipEditorBounds(of);
        const pxRect bounds = of.Get<Chip>().locked ? ContentBounds(world, of)
            : pxRect(editorBounds.x - 40.0, editorBounds.y - 40.0, editorBounds.width + 80.0, editorBounds.height + 80.0);
        const pxRect clear(HotbarRect().x + HotbarRect().width + 16.0, 150.0, view.width - HotbarRect().width - 40.0, view.height - 220.0);
        double zoom = 1.0;
        if (bounds.width > 0.0 && bounds.height > 0.0 && clear.width > 0.0 && clear.height > 0.0) {
            zoom = std::min(1.5, 0.9 * std::min(clear.width / bounds.width, clear.height / bounds.height));
        }
        const pxPoint middle(bounds.x + bounds.width * 0.5, bounds.y + bounds.height * 0.5);
        const double shiftX = clear.x + clear.width * 0.5 - view.width * 0.5;
        const double shiftY = clear.y + clear.height * 0.5 - view.height * 0.5;
        return Framing{pxPoint(middle.x - shiftX / zoom, middle.y - shiftY / zoom), zoom};
    };
    // Through the chips from the one on view down to `chip`: Esc comes back out through each, framed.
    std::vector<pixie::Entity> chain;
    const entt::entity viewed = ViewedChip(world);
    for (entt::entity id = chip.Id(); id != entt::null && id != viewed; id = ChipOf(world, id)) {
        chain.push_back(world.Wrap(id));
    }
    std::reverse(chain.begin(), chain.end());
    Framing from{camera.Center(), camera.Zoom()};
    for (const pixie::Entity through : chain) {
        cameras_.push_back(from);
        path_.push_back(through.Id());
        from = frame(through);
    }
    framing_ = from;
    ViewChip(world, chip.Id());
    clickedChip_ = {};
    CancelWiring();
    DropTool();
    selection_.clear();
    bend_.reset();
    menuOpen_ = false;
    pressed_ = {};
    boxing_ = false;
    const std::string name = chip.Has<Chip>() ? chip.Get<Chip>().name : chip.Get<Piece>().label;
    Say(world, chip.Get<Chip>().locked ? std::format("Inside \"{}\", read-only: Esc, or the trail above, goes back out.", name)
        : std::format("Editing \"{}\": drag wall ports, edit the circuit, then Save or Finish chip.", name));
}

void Sandbox::Leave(pixie::World& world, std::size_t depth) {
    if (depth >= path_.size()) {
        return;
    }
    framing_ = cameras_[depth];
    selection_.clear();
    path_.resize(depth);
    cameras_.resize(depth);
    ViewChip(world, path_.empty() ? entt::null : path_.back());
}

std::optional<Gear> Sandbox::GearOf(pixie::Entity chip, const pixie::Camera2D& camera) {
    const auto* piece = chip.TryGet<Piece>();
    const auto* transform = chip.TryGet<pixie::Transform2D>();
    if (piece == nullptr || transform == nullptr || piece->kind != PieceKind::Chip) {
        return std::nullopt;
    }
    const double zoom = camera.Zoom();
    const double radius = GearPixels(2.0 * BoxHalfSize(*piece).y * std::abs(transform->scale.x) * zoom);
    if (radius <= 0.0) {
        return std::nullopt;
    }
    // In from the corner at the screen's top right (Y down: the most of x - y), toward the middle.
    const PieceGeometry geometry = GeometryOf(*piece, *transform);
    pxPoint corner = transform->position;
    for (const pxPoint point : geometry.body) {
        if (point.x - point.y > corner.x - corner.y) {
            corner = point;
        }
    }
    const double dx = transform->position.x - corner.x;
    const double dy = transform->position.y - corner.y;
    const double length = std::hypot(dx, dy);
    if (length <= 0.0) {
        return std::nullopt;
    }
    const double inset = (radius + 4.0) * std::numbers::sqrt2 / zoom;
    return Gear{pxPoint(corner.x + dx / length * inset, corner.y + dy / length * inset), radius / zoom};
}

pixie::Entity Sandbox::GearAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double smallest = 0.0;
    const pxRect view = camera.VisibleWorld();
    EachPresented<const Piece, const pixie::Transform2D>(world, [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
        if (piece.kind != PieceKind::Chip || !OnView(entity) || !InView(view, piece, transform)) {
            return;
        }
        if (const std::optional<Gear> gear = GearOf(entity, camera)) {
            if (Distance(camera.WorldToScreen(gear->at), cursor) <= gear->radius * camera.Zoom() + 3.0 && (!found || gear->radius < smallest)) {
                found = entity;
                smallest = gear->radius;
            }
        }
    });
    return found;
}

std::optional<pxPoint> Sandbox::ResizeHandle(pixie::Entity chip, const pixie::Camera2D& camera) {
    const auto* piece = chip.TryGet<Piece>();
    const auto* transform = chip.TryGet<pixie::Transform2D>();
    if (piece == nullptr || transform == nullptr || piece->kind != PieceKind::Chip || (chip.Has<Inside>() && !OnEditableLevel(chip))) {
        return std::nullopt;
    }
    // The body's corner at the screen's bottom right (Y down: the most of x + y), the square inside it.
    const PieceGeometry geometry = GeometryOf(*piece, *transform);
    pxPoint corner = transform->position;
    for (const pxPoint point : geometry.body) {
        if (point.x + point.y > corner.x + corner.y) {
            corner = point;
        }
    }
    const double inset = kHandlePixels * 0.5 / camera.Zoom();
    return pxPoint(corner.x - inset, corner.y - inset);
}

std::vector<pxPoint> Sandbox::ResizeHandles(pixie::Entity chip, const pixie::Camera2D& camera) {
    if (!ResizeHandle(chip, camera)) return {};
    const auto half = BoxHalfSize(chip.Get<Piece>());
    const auto& t = chip.Get<pixie::Transform2D>();
    std::vector<pxPoint> result;
    for (const auto p : std::array{pxPoint(-half.x, -half.y), pxPoint(0, -half.y), pxPoint(half.x, -half.y),
             pxPoint(half.x, 0), pxPoint(half.x, half.y), pxPoint(0, half.y), pxPoint(-half.x, half.y), pxPoint(-half.x, 0)})
        result.push_back(BoxPoint(t, p));
    return result;
}

void Sandbox::Resize(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor, bool keepAspect) {
    if (!resizing_.IsAlive() || !resizing_.Has<Chip>()) {
        resizing_ = {};
        return;
    }
    Checkpoint(world);
    // In the chip's own space as the drag began: the opposite corner stays, the handle's follows the
    // cursor.
    const pxPoint anchor(-resizeCorner_.x, -resizeCorner_.y);
    const pxPoint at = BoxLocal(resizeFrom_, camera.ScreenToWorld(cursor));
    const double sx = resizeCorner_.x >= 0.0 ? 1.0 : -1.0;
    const double sy = resizeCorner_.y >= 0.0 ? 1.0 : -1.0;
    pxVec2 half(std::max((at.x - anchor.x) * sx, 1.0) * 0.5, std::max((at.y - anchor.y) * sy, 1.0) * 0.5);
    if (!(resizeAxes_ & 1)) half.x = resizeHalf_.x;
    if (!(resizeAxes_ & 2)) half.y = resizeHalf_.y;
    pixie::Transform2D& transform = resizing_.Get<pixie::Transform2D>();
    if (resizing_.Get<Chip>().device) {
        // Device faces stretch with the box; Shift keeps their original aspect ratio.
        double fx = half.x / resizeHalf_.x, fy = half.y / resizeHalf_.y;
        if (keepAspect) fx = fy = resizeAxes_ == 2 ? fy : resizeAxes_ == 1 ? fx : std::max(fx, fy);
        fx = std::clamp(fx, 0.2 / std::abs(resizeFrom_.scale.x), 64.0 / std::abs(resizeFrom_.scale.x));
        fy = std::clamp(fy, 0.2 / std::abs(resizeFrom_.scale.y), 64.0 / std::abs(resizeFrom_.scale.y));
        half = pxVec2(resizeHalf_.x * fx, resizeHalf_.y * fy);
        transform.scale = pxVec2(resizeFrom_.scale.x * fx, resizeFrom_.scale.y * fy);
    } else {
        if (keepAspect) {
            const double factor = resizeAxes_ == 1 ? half.x / resizeHalf_.x : resizeAxes_ == 2 ? half.y / resizeHalf_.y
                : std::max<double>(half.x / resizeHalf_.x, half.y / resizeHalf_.y);
            half = pxVec2(resizeHalf_.x * factor, resizeHalf_.y * factor);
        }
        ResizeChip(world, resizing_, 2.0 * half.x, 2.0 * half.y);
        half = BoxHalfSize(resizing_.Get<Piece>());
    }
    transform.position = BoxPoint(resizeFrom_, pxPoint((resizeAxes_ & 1) ? anchor.x + sx * half.x : 0.0,
                                                     (resizeAxes_ & 2) ? anchor.y + sy * half.y : 0.0));
    world.ResetInterpolation(resizing_);
    if (auto* inside = resizing_.TryGet<Inside>()) {
        inside->position = transform.position;
        inside->rotation = transform.rotation;
        inside->scale = transform.scale;
    }
    RouteWiresOf(world, resizing_);
}

pixie::Entity Sandbox::OperableAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    const pxPoint at = camera.ScreenToWorld(cursor);
    EachPresented<const Piece, const pixie::Transform2D, const Inside>(world,
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D&, const Inside& inside) {
            const bool operable = piece.kind == PieceKind::Pinpad || piece.kind == PieceKind::Keypad || piece.kind == PieceKind::Button ||
                                  piece.kind == PieceKind::Power || piece.kind == PieceKind::Clock;
            if (!found && operable && inside.shown && inside.port < 0 && OnPiece(entity, at)) {
                found = entity;
            }
        });
    return found;
}

pixie::Entity Sandbox::ChipAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double smallest = 0.0;
    const pxPoint at = camera.ScreenToWorld(cursor);
    EachPresented<const Piece, const pixie::Transform2D>(world, [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
        if (piece.kind != PieceKind::Chip || !OnView(entity) || !BodyContains(piece, transform, at)) {
            return;
        }
        const pxVec2 half = BoxHalfSize(piece);
        const double area = half.x * half.y * transform.scale.x * transform.scale.x;
        if (!found || area < smallest) {
            found = entity;
            smallest = area;
        }
    });
    return found;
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
        namingChip_ = false;
        return;
    }
    if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::Key::KeypadEnter)) {
        if (labelling_) {
            if (labelling_.IsAlive()) {
                Checkpoint(world);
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
        if (namingChip_) {
            command_ = Command{Action::SaveChip, std::nullopt, *naming_, {}, std::nullopt, savingChip_.Id(), false};
        } else if (namingSave_) {
            lastSave_ = *naming_;
            command_ = Command{Action::Save, std::nullopt, *naming_, {}, std::nullopt};
        } else {
            command_ = Command{Action::Template, std::nullopt, *naming_, {}, std::nullopt};
        }
        naming_.reset();
        namingSave_ = false;
        namingChip_ = false;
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
    catalogTool_ = nullptr;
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
    catalogTool_ = nullptr;
    CancelWiring();
}

void Sandbox::DropTool() {
    tool_.reset();
    templateTool_.reset();
    catalogTool_ = nullptr;
}

void Sandbox::OpenCatalog(CatalogPage page) {
    DropTool();
    CancelWiring();
    buildingChip_ = false;
    menuOpen_ = false;
    message_.clear();
    catalog_.Open(page);
}

void Sandbox::ChooseCatalogEntry(pixie::World& world, const CatalogEntry& entry) {
    if (Viewing() && (!EditingChip(world) || entry.Example())) {
        Say(world, entry.Example() ? "Return to the main circuit before opening an example." : "Unlock the chip to add parts.");
        return;
    }
    DropTool();
    CancelWiring();
    page_ = Page::Pieces;
    if (entry.primitive && !entry.practice) {
        ChooseTool(*entry.primitive);
    } else if (entry.Example()) {
        const auto path = entry.File();
        SaveInfo info{path, std::string(entry.circuit), entry.Bundle() ? "bundles" : "circuits", entry.Bundle(), true};
        command_ = Command{Action::Load, std::nullopt, info.name, path, info};
        command_->example = &entry;
    } else {
        catalogTool_ = &entry;
    }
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
    EachPresented<const Piece, const pixie::Transform2D>(world,
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (!OnEditableLevel(entity)) {
                return;
            }
            const PieceGeometry geometry = GeometryOf(piece, transform);
            const auto consider = [&](const Pin& pin, bool output, int index) {
                const double d = Distance(camera.WorldToScreen(pin.end), cursor);
                if (d <= nearest) {
                    nearest = d;
                    best = PinRef{entity, output, index};
                }
            };
            for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
                if (entity.Has<Inside>() && entity.Get<Inside>().port >= 0 && IsOutputPort(piece.kind)) continue;
                consider(geometry.outputs[i], true, static_cast<int>(i));
            }
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                if (entity.Has<Inside>() && entity.Get<Inside>().port >= 0 && IsInputPort(piece.kind)) continue;
                consider(geometry.inputs[i], false, static_cast<int>(i));
            }
        });
    return best;
}

pixie::Entity Sandbox::PieceAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    const pxPoint at = camera.ScreenToWorld(cursor);
    pixie::Entity found;
    EachPresented<const Piece, const pixie::Transform2D>(world,
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (OnEditableLevel(entity) && BodyContains(piece, transform, at)) {
                found = entity;
            }
        });
    return found;
}

namespace {

// Whether a wire is on the level the player looks at: at the top while no chip is viewed, else right
// inside the chip viewed.
bool OnLevel(pixie::Entity wire, entt::entity viewed) {
    const auto* inside = wire.TryGet<Inside>();
    return viewed == entt::null ? inside == nullptr : inside != nullptr && inside->chip == viewed;
}

// Mixes `value` into `key` (FNV-1a over its bytes).
void Mix(std::uint64_t& key, std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        key = (key ^ ((value >> (i * 8)) & 0xffu)) * 1099511628211ull;
    }
}

void Mix(std::uint64_t& key, double value) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
    Mix(key, bits);
}

} // namespace

const std::vector<Junction>& Sandbox::Junctions(pixie::World& world) {
    std::vector<pixie::Entity> wires;
    std::uint64_t key = 14695981039346656037ull;
    const entt::entity viewed = ViewedChip(world);
    Mix(key, static_cast<std::uint64_t>(entt::to_integral(viewed)));
    EachPresented<const Wire, const pixie::Path>(world, [&](pixie::Entity entity, const Wire& wire, const pixie::Path& path) {
        if (!OnLevel(entity, viewed)) {
            return;
        }
        wires.push_back(entity);
        Mix(key, static_cast<std::uint64_t>(entt::to_integral(entity.Id())));
        Mix(key, static_cast<std::uint64_t>(entt::to_integral(wire.from)));
        Mix(key, static_cast<std::uint64_t>(wire.fromPin));
        for (const pxPoint p : path.points) {
            Mix(key, p.x);
            Mix(key, p.y);
        }
        if (const auto* transform = entity.TryGet<pixie::Transform2D>()) {
            Mix(key, transform->position.x);
            Mix(key, transform->position.y);
            Mix(key, transform->rotation);
            Mix(key, transform->scale.x);
            Mix(key, transform->scale.y);
        }
    });
    if (!junctionsKnown_ || key != junctionsKey_) {
        // The World's order, oldest first, so a junction lists its wires as they were made.
        std::reverse(wires.begin(), wires.end());
        junctions_ = FindJunctions(wires);
        junctionsKey_ = key;
        junctionsKnown_ = true;
    }
    return junctions_;
}

std::optional<Junction> Sandbox::JunctionAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    std::optional<Junction> best;
    double nearest = kJunctionReach;
    for (const Junction& junction : Junctions(world)) {
        const double d = Distance(camera.WorldToScreen(junction.at), cursor);
        if (d <= nearest) {
            nearest = d;
            best = junction;
        }
    }
    return best;
}

pxColorRgba Sandbox::JunctionColor(std::size_t index) {
    static constexpr std::array<pxColorRgba, 6> kColors = {pxColorRgba(40, 220, 255), pxColorRgba(255, 70, 220),
                                                           pxColorRgba(140, 255, 90), pxColorRgba(255, 160, 40),
                                                           pxColorRgba(170, 130, 255), pxColorRgba(255, 255, 255)};
    return kColors[index % kColors.size()];
}

std::string Sandbox::DescribeWire(pixie::World& world, pixie::Entity wire) {
    const auto* w = wire.TryGet<Wire>();
    if (w == nullptr) {
        return {};
    }
    const auto name = [&](entt::entity id) -> std::string {
        if (!world.Registry().valid(id)) {
            return "(gone)";
        }
        const pixie::Entity piece = world.Wrap(id);
        const Piece* p = piece.TryGet<Piece>();
        std::string base = p != nullptr && !p->label.empty() ? p->label
                           : piece.Has<pixie::Name>()       ? piece.Get<pixie::Name>().value
                           : p != nullptr                   ? std::string(DisplayName(p->kind))
                                                            : std::string("piece");
        return std::format("{} #{}", base, static_cast<std::uint64_t>(entt::to_entity(id)));
    };
    std::string from = name(w->from);
    if (world.Registry().valid(w->from)) {
        if (const auto* p = world.Registry().try_get<Piece>(w->from); p != nullptr && OutputCount(*p) > 1) {
            from += std::format(" out {}", w->fromPin + 1);
        }
    }
    return std::format("{} -> {}, input {}", from, name(w->to), w->toPin + 1);
}

pixie::Entity Sandbox::WireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double nearest = kWireReach;
    world.Each<const Wire, const pixie::Path>([&](pixie::Entity entity, const Wire&, const pixie::Path& path) {
        if (!OnEditableLevel(entity)) {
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

pixie::Entity Sandbox::HoverWireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    pixie::Entity found;
    double nearest = kWireReach;
    EachPresented<const Wire, const pixie::Path>(world, [&](pixie::Entity wire, const Wire&, const pixie::Path& path) {
        if (!path.visible || path.points.size() < 2) return;
        const auto* placed = wire.TryGet<pixie::Transform2D>();
        const auto transform = placed ? *placed : pixie::Transform2D{};
        double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
        for (const auto p : path.points) {
            const auto at = camera.WorldToScreen(BoxPoint(transform, p));
            left = std::min(left, at.x); top = std::min(top, at.y);
            right = std::max(right, at.x); bottom = std::max(bottom, at.y);
        }
        if (cursor.x < left - nearest || cursor.x > right + nearest || cursor.y < top - nearest || cursor.y > bottom + nearest) return;
        // Sample rounded corners only for paths whose screen bounds can contain the cursor.
        const auto line = pixie::PathLine(path, transform);
        for (std::size_t i = 1; i < line.size(); ++i) {
            const double d = DistanceToSegment(cursor, camera.WorldToScreen(line[i-1]), camera.WorldToScreen(line[i]));
            if (d <= nearest) { nearest = d; found = wire; }
        }
    });
    return found;
}

std::optional<BendRef> Sandbox::BendAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) const {
    std::optional<BendRef> best;
    double nearest = kPinReach;
    world.Each<const Wire>([&](pixie::Entity wire, const Wire& data) {
        if (!OnEditableLevel(wire)) return;
        const std::vector<pxPoint>& bends = data.bends;
        for (std::size_t i = 0; i < bends.size(); ++i) {
            const double d = Distance(camera.WorldToScreen(bends[i]), cursor);
            if (d <= nearest) {
                nearest = d;
                best = BendRef{wire, i};
            }
        }
    });
    return best;
}

void Sandbox::BeginNodeDrag(std::span<const pixie::Entity> wires, pxPoint at) {
    nodeWires_.clear();
    nodeBends_.clear();
    selection_.clear();
    for (const auto wire : wires) {
        if (!OnEditableLevel(wire)) continue;
        nodeWires_.push_back({wire, wire.Get<Wire>().bends});
        selection_.push_back(wire.Id());
    }
    nodeAt_ = at;
    pressCursor_ = cursor_;
    pressed_ = {};
    dragging_ = false;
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
        Checkpoint(world);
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
    EachPresented<const Piece, const pixie::Transform2D>(world,
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (!OnEditableLevel(entity)) {
                return;
            }
            const PieceGeometry geometry = GeometryOf(piece, transform);
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                if (entity.Has<Inside>() && entity.Get<Inside>().port >= 0 && IsInputPort(piece.kind)) continue;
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
    const pxVec2 view(viewport.width, viewport.height);
    if (catalog_.IsOpen()) {
        catalog_.SetViewport(viewport);
        if (const auto* entry = catalog_.Update(input, !world.Registry().storage<Piece>().empty()))
            ChooseCatalogEntry(world, *entry);
        return;
    }
    if (chipSaveChoice_) {
        const auto choose = [&](int index) {
            if (index == 0 && (savingChip_.Get<Chip>().documentPath.empty() || !std::filesystem::exists(savingChip_.Get<Chip>().documentPath))) return;
            chipSaveChoice_ = false;
            if (index == 2) return;
            if (index == 0 && savingChip_.IsAlive() && !savingChip_.Get<Chip>().documentPath.empty()) {
                command_ = Command{Action::SaveChip, std::nullopt, savingChip_.Get<Chip>().name,
                    savingChip_.Get<Chip>().documentPath, std::nullopt, savingChip_.Id(), true};
            } else {
                namingChip_ = true;
                naming_ = savingChip_.Get<Chip>().name == "New chip" ? std::string() : savingChip_.Get<Chip>().name;
            }
        };
        if (input.WasPressed(pixie::Key::Escape)) choose(2);
        if (input.WasPressed(pixie::MouseButton::Left)) for (int i = 0; i < 3; ++i)
            if (ChipSaveButtonRect(i, pxVec2(viewport.width, viewport.height)).Contains(cursor_)) choose(i);
        return;
    }
    if (resizingEditor_ && input.IsDown(pixie::MouseButton::Left)) {
        if (const auto editor = EditingChip(world)) {
            Checkpoint(world);
            const auto delta = camera.ScreenToWorld(cursor_) - editorResizeStart_;
            const double scale = editor.Get<Chip>().contentScale;
            double left = editorResizeBounds_.x, top = editorResizeBounds_.y;
            double right = left + editorResizeBounds_.width, bottom = top + editorResizeBounds_.height;
            const double minWidth = 128.0 / scale;
            const double minHeight = std::max(96.0, 2.0 * (std::max(editor.Get<Piece>().inputs, editor.Get<Piece>().outputs) * kPinPitch * 0.5 + 8.0)) / scale;
            if (editorResizeEdges_ & 1) left = std::min(left + delta.x, right - minWidth);
            if (editorResizeEdges_ & 2) right = std::max(right + delta.x, left + minWidth);
            if (editorResizeEdges_ & 4) top = std::min(top + delta.y, bottom - minHeight);
            if (editorResizeEdges_ & 8) bottom = std::max(bottom + delta.y, top + minHeight);
            ResizeChipBounds(world, editor, {left, top, right - left, bottom - top});
            PlaceContents(world, nullptr);
        }
        return;
    }
    if (input.WasReleased(pixie::MouseButton::Left)) resizingEditor_ = false;
    viewMiddle_ = camera.ScreenToWorld(pxPoint(viewport.width * 0.5, viewport.height * 0.5));
    if (!message_.empty() && world.Elapsed() > messageUntil_) {
        message_.clear();
    }
    if (IsWiring() && !GeometryOf(wiringFrom_)) {
        CancelWiring();
    }
    // A chip entered that is gone: back to the top.
    if (!path_.empty() && ViewedChip(world) != path_.back()) {
        Leave(world, 0);
    }
    if (path_.empty() && ViewedChip(world) != entt::null) {
        ViewChip(world, entt::null);
    }
    if (!nodeWires_.empty() && (input.WasPressed(pixie::Key::Escape) || input.WasPressed(pixie::MouseButton::Right))) {
        for (const auto& captured : nodeWires_) {
            if (!captured.entity.IsAlive() || !OnEditableLevel(captured.entity)) continue;
            captured.entity.Get<Wire>().bends = captured.bends;
            RouteAgain(world, captured.entity);
        }
        nodeWires_.clear();
        nodeBends_.clear();
        bend_.reset();
        dragging_ = false;
        return;
    }
    loadBrowser_.SetViewport(viewport);
    if (pieceMenu_.IsOpen()) {
        if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::MouseButton::Left)) Checkpoint(world);
        pieceMenu_.SetViewport(viewport);
        if (const auto message = pieceMenu_.Update(world, input); !message.empty()) Say(world, message);
        return;
    }
    if (IsLoadMenuOpen()) {
        const bool control = input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl);
        if (input.WasPressed(pixie::Key::Escape) || input.WasPressed(pixie::MouseButton::Right) ||
            (control && input.WasPressed(pixie::Key::O))) {
            menuOpen_ = false;
            return;
        }
        loadBrowser_.Input(input);
        if (input.WasPressed(pixie::MouseButton::Left)) {
            if (!loadBrowser_.Bounds().Contains(cursor_)) {
                menuOpen_ = false;
            } else if (const auto index = loadBrowser_.Press(cursor_)) {
                const auto& save = loadBrowser_.Saves()[*index];
                command_ = Command{Action::Load, loadAt_, save.name, save.path, save};
                menuOpen_ = false;
            }
        }
        return;
    }
    const bool click = input.WasPressed(pixie::MouseButton::Left);
    const bool control = input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl);
    if (!naming_ && !panel_.Focus() && !menuOpen_ && !dragging_ && !boxing_ && !pressed_.IsAlive() &&
        !resizing_.IsAlive() && !resizingEditor_ && nodeWires_.empty()) {
        if (lesson_ && !Viewing() && !control && input.WasPressed(pixie::Key::H)) {
            showLesson_ = !showLesson_;
            return;
        }
        if (ShowingLesson() && LessonBounds(view, lesson_->Cpu8()).width > 0 && LessonBounds(view, lesson_->Cpu8()).Contains(cursor_) &&
            (click || input.WasPressed(pixie::MouseButton::Right))) {
            if (click && cursor_.y < LessonBounds(view).y + 31) showLesson_ = false;
            return;
        }
        if ((!control && input.WasPressed(pixie::Key::C)) || (click && CatalogButton(view).Contains(cursor_))) {
            if (Viewing() && !EditingChip(world)) Say(world, "Press E to unlock the chip before placing components.");
            else OpenCatalog(CatalogPage::Basic);
            return;
        }
        if (click && ShowWelcome(world, view)) {
            if (WelcomeButton(view, true).Contains(cursor_)) {
                ChooseCatalogEntry(world, *FindExample("first light"));
                return;
            }
            if (WelcomeButton(view, false).Contains(cursor_)) {
                OpenCatalog(CatalogPage::Basic);
                return;
            }
        }
    }
    // The panel first: a click on it, or keys typed into its boxes, are not the circuit's. Not while
    // a name is typed, which takes the keys.
    if (!naming_) {
        std::string said;
        const bool taken = panel_.Update(world, input, pxVec2(viewport.width, viewport.height), said);
        if (!said.empty()) {
            Say(world, said);
        }
        if (taken) {
            return;
        }
    }
    Keys(world, camera, input);
    if (naming_ || IsLoadMenuOpen()) {
        return;
    }
    // A right click cancels the wire being drawn, else puts the chosen piece down, else removes the wire
    // into the input under the cursor.
    if (input.WasPressed(pixie::MouseButton::Right)) {
        if (IsWiring()) {
            CancelWiring();
        } else if (menuOpen_) {
            menuOpen_ = false;
        } else if ((!Viewing() || EditingChip(world)) && !OverHotbar(cursor_) &&
                   pieceMenu_.Open(PieceAt(world, camera, cursor_), cursor_, viewport)) {
            DropTool();
            pressed_ = {};
            resizing_ = {};
            dragging_ = false;
            boxing_ = false;
            return;
        } else if (HasTool()) {
            DropTool();
        } else if (!Viewing() || EditingChip(world)) {
            Unwire(world, camera);
        }
    }
    if (input.WasPressed(pixie::MouseButton::Left)) {
        Press(world, camera, input);
    }
    if (resizing_.IsAlive() && input.IsDown(pixie::MouseButton::Left)) {
        Resize(world, camera, cursor_, input.IsDown(pixie::Key::LeftShift) || input.IsDown(pixie::Key::RightShift));
    }
    if ((pressed_.IsAlive() || !nodeWires_.empty()) && input.IsDown(pixie::MouseButton::Left)) {
        Drag(world, camera, cursor_);
    }
    if (input.WasReleased(pixie::MouseButton::Left)) {
        resizing_ = {};
        Release(world, camera, cursor_);
    }
}

bool Sandbox::Enabled(pixie::World& world, Action action) const {
    if (action == Action::RevealAll) return !world.Registry().storage<Chip>().empty();
    // Inside a chip, which is read-only, only what acts on the whole circuit.
    if (Viewing() && !EditingChip(world) && action != Action::New && action != Action::Save && action != Action::Load) {
        return false;
    }
    switch (action) {
    case Action::Delete: return SelectedBend() || !Selection(world).empty() || !SelectedWires(world).empty();
    case Action::Copy:
        return !Selection(world).empty();
    case Action::Template: return !EditingChip(world) && !Selection(world).empty();
    case Action::Explode:
        return std::any_of(selection_.begin(), selection_.end(), [&](entt::entity id) {
            const auto* piece = world.Registry().valid(id) ? world.Registry().try_get<Piece>(id) : nullptr;
            return piece != nullptr && piece->kind == PieceKind::Chip;
        });
    case Action::Paste: return !clipboard_.empty();
    case Action::New:
    case Action::Save:
    case Action::Load: return true;
    case Action::Build: return true;
    case Action::RevealAll: return true;
    case Action::SaveChip: return true;
    case Action::Place: return templateTool_.has_value() || catalogTool_;
    }
    return false;
}

void Sandbox::Act(pixie::World& world, Action action, std::optional<pxPoint> at) {
    if (action == Action::RevealAll) {
        bool reveal = false;
        world.Each<const Chip>([&](pixie::Entity, const Chip& c) { reveal = reveal || !c.revealed; });
        world.Each<Chip>([&](pixie::Entity, Chip& c) { c.revealed = reveal; c.placed = false; });
        std::vector<pixie::Entity> boards;
        world.Each<const Chip>([&](pixie::Entity e, const Chip& c) { if (c.board) boards.push_back(e); });
        for (const auto board : boards) RevealCircuitBoard(world, board, reveal);
        PlaceContents(world, nullptr);
        Say(world, reveal ? "All chip contents revealed; locks are unchanged." : "All chip contents hidden.");
        return;
    }
    // Inside a chip, which is read-only, only what acts on the whole circuit: New, Save, Load.
    if (Viewing() && !EditingChip(world) && action != Action::New && action != Action::Save && action != Action::Load) {
        Say(world, "Inside a chip, which is read-only: Esc goes back out.");
        return;
    }
    if (action == Action::Delete) {
        if (Enabled(world, action)) {
            DeleteSelection(world);
        } else {
            Say(world, "Nothing is selected to delete.");
        }
        return;
    }
    if (action == Action::Build) {
        if (EditingChip(world)) { Act(world, Action::Save, std::nullopt); return; }
        buildingChip_ = !buildingChip_;
        DropTool(); CancelWiring(); selection_.clear();
        Say(world, buildingChip_ ? "Build chip: drag a box around the circuit and its In/Out ports. Esc cancels." : "Build chip cancelled.");
        return;
    }
    if (action == Action::Template) {
        if (EditingChip(world)) { Say(world, "Use Save or Finish chip to save this chip document."); return; }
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
        savingChip_ = EditingChip(world);
        if (!savingChip_) {
            const auto selected = Selection(world);
            if (selected.size() == 1 && selected.front().Has<Chip>() &&
                (!selected.front().Get<Chip>().locked || !selected.front().Get<Chip>().documentPath.empty())) savingChip_ = selected.front();
        }
        if (savingChip_) {
            if (savingChip_.Get<Chip>().documentPath.empty()) {
                const auto candidate = SavesFolder("LogicSandbox") / "bundles" / (pixie::UserDataFolderName(savingChip_.Get<Chip>().name) + ".json");
                if (std::filesystem::exists(candidate)) savingChip_.Get<Chip>().documentPath = candidate.string();
            }
            chipSaveChoice_ = true;
            DropTool(); CancelWiring();
            return;
        }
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
        if (menuOpen_) {
            loadBrowser_.ScrollToStart();
            if (pressed_.IsAlive() && pressed_.Get<Piece>().kind == PieceKind::Button) HoldButton(pressed_, false);
            pressed_ = {};
            resizing_ = {};
            dragging_ = false;
            boxing_ = false;
        }
        // A part loads in the middle of the circuit's view, out of any chip.
        loadAt_ = cameras_.empty() ? viewMiddle_ : cameras_.front().center;
        return;
    }
    command_ = Command{action, at, {}, {}, std::nullopt};
}

void Sandbox::DeleteSelection(pixie::World& world) {
    Checkpoint(world);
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
    if (const auto editor = EditingChip(world)) RefreshChipPorts(world, editor);
}

bool Sandbox::Shown(pixie::Entity entity) {
    return OnView(entity);
}

void Sandbox::ExplodeSelection(pixie::World& world) {
    Checkpoint(world);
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
    if (const auto editor = EditingChip(world)) {
        for (const auto e : loose) AttachToEditingChip(world, e);
        std::vector<pixie::Entity> wires;
        world.Each<const Wire>([&](pixie::Entity e, const Wire& wire) {
            const auto from = world.Wrap(wire.from), to = world.Wrap(wire.to);
            if (!e.Has<Inside>() && from.Has<Inside>() && to.Has<Inside>() &&
                from.Get<Inside>().chip == editor.Id() && to.Get<Inside>().chip == editor.Id()) wires.push_back(e);
        });
        for (const auto e : wires) AttachToEditingChip(world, e);
    }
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
        if (OnEditableLevel(entity) && c.x >= left && c.x <= right && c.y >= top && c.y <= bottom && !selected(entity.Id())) {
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
    // Inside a chip: Space and . still run the signals, Esc goes out a level, and nothing edits.
    if (!control && Viewing() && input.WasPressed(pixie::Key::E)) {
        const auto chip = world.Wrap(ViewedChip(world));
        if (chip.Has<Chip>()) {
            Checkpoint(world);
            chip.Get<Chip>().locked = !chip.Get<Chip>().locked;
            chip.Get<Chip>().placed = false;
            selection_.clear();
            Say(world, chip.Get<Chip>().locked ? "Chip locked." : "Chip unlocked: edit this instance; Save writes a chip document.");
        }
        return;
    }
    if (Viewing() && !EditingChip(world)) {
        if (input.WasPressed(pixie::Key::Space)) {
            panel_.TogglePause();
            Say(world, panel_.Paused() ? "Paused: . runs one step, Space runs again." : "Running.");
        }
        if (input.WasPressed(pixie::Key::Period) && panel_.Paused()) {
            panel_.RequestStep();
        }
        if (input.WasPressed(pixie::Key::R) || input.WasPressed(pixie::Key::F)) {
            Say(world, "Unlock the chip before editing its contents.");
        }
        if (input.WasPressed(pixie::Key::Escape)) {
            if (menuOpen_) {
                menuOpen_ = false;
            } else if (!selection_.empty()) {
                selection_.clear();
            } else {
                Leave(world, path_.size() - 1);
            }
        }
        return;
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
    // Space pauses the signals and runs them again; while paused, . runs one step.
    if (input.WasPressed(pixie::Key::Space)) {
        panel_.TogglePause();
        Say(world, panel_.Paused() ? "Paused: . runs one step, Space runs again." : "Running.");
    }
    if (input.WasPressed(pixie::Key::Period) && panel_.Paused()) {
        panel_.RequestStep();
    }
    // Tab switches the hotbar's page; showing the templates reads them again.
    if (input.WasPressed(pixie::Key::Tab)) {
        catalogTool_ = nullptr;
        page_ = page_ == Page::Pieces ? Page::Templates : Page::Pieces;
        menuOpen_ = false;
        templatesWanted_ = page_ == Page::Templates;
    }
    if (input.WasPressed(pixie::Key::Escape)) {
        if (buildingChip_) {
            buildingChip_ = false; boxing_ = false;
        } else if (IsWiring()) {
            CancelWiring();
        } else if (menuOpen_) {
            menuOpen_ = false;
        } else if (HasTool()) {
            DropTool();
        } else if (EditingChip(world) && selection_.empty()) {
            Leave(world, path_.size() - 1);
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
        Checkpoint(world);
        const bool turn = input.WasPressed(pixie::Key::R);
        for (pixie::Entity piece : selected) {
            auto& transform = piece.Get<pixie::Transform2D>();
            if (turn) {
                transform.rotation = std::remainder(transform.rotation + std::numbers::pi / 2.0, 2.0 * std::numbers::pi);
            } else {
                transform.scale.x = -transform.scale.x;
            }
            world.ResetInterpolation(piece);
            if (auto* inside = piece.TryGet<Inside>()) {
                inside->position = transform.position; inside->rotation = transform.rotation; inside->scale = transform.scale;
            }
            if (const auto editor = EditingChip(world)) editor.Get<Chip>().placed = false;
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
        Checkpoint(world);
        for (pixie::Entity piece : selected) {
            Piece& p = piece.Get<Piece>();
            if (p.kind == PieceKind::Clock) {
                const double rate = std::clamp(0.5 / p.period * (more ? 2.0 : 0.5), 0.0625, kMaximumClockRate);
                ConfigureClockRate(piece, rate);
                Say(world, std::format("Clock: {:g} complete pulses per simulation second.", rate));
                continue;
            }
            const bool bus = p.kind == PieceKind::Pack || p.kind == PieceKind::Unpack;
            if (!IsGate(p.kind) && p.kind != PieceKind::Probe && p.kind != PieceKind::Display8 && !bus) {
                continue;
            }
            // A numeric display takes a digit, seven inputs, at a time.
            const int step = p.kind == PieceKind::Display8 ? 7 : 1;
            const int before = InputCount(p.kind, p.inputs);
            if (bus) {
                const int width = std::clamp(before + (more ? 1 : -1), 1, kEditableBusLanes);
                ConfigureBusWidth(world, piece, width);
                Say(world, std::format("Bus of {} bits.", width));
                continue;
            }
            p.inputs = InputCount(p.kind, before + (more ? step : -step));
            if (p.inputs < before) {
                RemoveWiresFrom(world, piece, p.inputs);
            }
            if (p.kind == PieceKind::Display8) {
                Say(world, std::format("Numeric display {}.", DisplayDigits(p)));
            }
            MarkPieceDirty(piece);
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
        for (std::size_t i = 0; i < templates_.size(); ++i) {
            if (MenuRowRect(static_cast<int>(i)).Contains(cursor_)) {
                ChooseTemplate(i);
                break;
            }
        }
        return;
    }
    // The toolbar catches its clicks, buttons or not.
    if (const auto button = ButtonAt(cursor_, camera.Viewport().width)) {
        Act(world, *button, std::nullopt);
        return;
    }
    if (OverToolbar(cursor_, camera.Viewport().width)) {
        return;
    }
    if (buildingChip_) {
        boxing_ = true; boxStart_ = cursor_; boxBase_.clear();
        return;
    }
    if (const auto editor = EditingChip(world)) {
        const auto bounds = ChipEditorBounds(editor);
        const auto a = camera.WorldToScreen({bounds.x, bounds.y});
        const auto b = camera.WorldToScreen({bounds.x + bounds.width, bounds.y + bounds.height});
        unsigned edges = 0;
        if (cursor_.y >= a.y - kHandlePixels && cursor_.y <= b.y + kHandlePixels) {
            if (std::abs(cursor_.x - a.x) <= kHandlePixels) edges |= 1;
            if (std::abs(cursor_.x - b.x) <= kHandlePixels) edges |= 2;
        }
        if (cursor_.x >= a.x - kHandlePixels && cursor_.x <= b.x + kHandlePixels) {
            if (std::abs(cursor_.y - a.y) <= kHandlePixels) edges |= 4;
            if (std::abs(cursor_.y - b.y) <= kHandlePixels) edges |= 8;
        }
        // Port bodies retain priority, including when they lie directly on a wall.
        if (edges && !PieceAt(world, camera, cursor_) && !IsWiring()) {
            editorResizeEdges_ = edges;
            editorResizeBounds_ = bounds;
            editorResizeStart_ = camera.ScreenToWorld(cursor_);
            resizingEditor_ = true;
            return;
        }
    }
    const auto lockSelection = Selection(world);
    if (lockSelection.size() == 1 && lockSelection.front().Has<Chip>()) {
        const auto selectedChip = lockSelection.front();
        if (const auto lock = LockOf(selectedChip, camera);
            lock && Distance(camera.WorldToScreen(lock->at), cursor_) <= lock->radius * camera.Zoom() + 3.0) {
            Checkpoint(world);
            selectedChip.Get<Chip>().locked = !selectedChip.Get<Chip>().locked;
            selectedChip.Get<Chip>().placed = false;
            if (!selectedChip.Get<Chip>().locked) Enter(world, camera, selectedChip);
            return;
        }
    }
    // The trail's names go back out; a gear goes in.
    for (std::size_t depth = 0; depth < crumbs_.size(); ++depth) {
        const pxRect& r = crumbs_[depth];
        if (cursor_.x >= r.x && cursor_.x <= r.x + r.width && cursor_.y >= r.y && cursor_.y <= r.y + r.height) {
            Leave(world, depth);
            return;
        }
    }
    // A gear reveals its chip's content in its box, or hides it again.
    // The handle of the one chip selected resizes it.
    if (const std::vector<pixie::Entity> selected = Selection(world); selected.size() == 1 && (!Viewing() || EditingChip(world))) {
        for (const auto handle : ResizeHandles(selected.front(), camera)) {
            if (Distance(camera.WorldToScreen(handle), cursor_) > kHandlePixels) continue;
            resizing_ = selected.front();
            resizeFrom_ = resizing_.Get<pixie::Transform2D>();
            resizeHalf_ = BoxHalfSize(resizing_.Get<Piece>());
            resizeCorner_ = BoxLocal(resizeFrom_, handle);
            resizeAxes_ = (std::abs(resizeCorner_.x) > 1e-6 ? 1u : 0u) | (std::abs(resizeCorner_.y) > 1e-6 ? 2u : 0u);
            resizeCorner_ = pxPoint((resizeAxes_ & 1) ? std::copysign(resizeHalf_.x, resizeCorner_.x) : 0,
                                   (resizeAxes_ & 2) ? std::copysign(resizeHalf_.y, resizeCorner_.y) : 0);
            return;
        }
    }
    // A gear reveals its chip's circuit in its box, a device's in place of its face, or hides it.
    if (pixie::Entity chip = GearAt(world, camera, cursor_)) {
        if (chip.Get<Chip>().board) {
            RevealCircuitBoard(world, chip, !chip.Get<Chip>().revealed);
            const bool all = chip.Get<Chip>().revealed;
            // Framing is consumed by the project after this input dispatch.
            auto framed = camera;
            FrameCircuitBoard(world, framed, chip, all);
            framing_ = Framing{framed.Center(), framed.Zoom()};
            return;
        }
        RevealChip(world, chip, !chip.Get<Chip>().revealed);
        return;
    }
    // A pinpad's key, a button, a switch inside a chip: pressed as at the top, nothing selected.
    if (pixie::Entity operable = EditingChip(world) ? pixie::Entity{} : OperableAt(world, camera, cursor_)) {
        pressed_ = operable;
        pressCursor_ = cursor_;
        dragging_ = false;
        pressPositions_.clear();
        if (operable.Get<Piece>().kind == PieceKind::Button) {
            HoldButton(operable, true);
        }
        clickedChip_ = {};
        return;
    }
    // A double click on a chip goes inside it, at full size.
    if (pixie::Entity chip = ChipAt(world, camera, cursor_)) {
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (clickedChip_.Id() == chip.Id() && now - clickedAt_ <= kDoubleClick) {
            Enter(world, camera, chip);
            return;
        }
        clickedChip_ = chip;
        clickedAt_ = now;
    } else {
        clickedChip_ = {};
    }
    // Inside a chip a click selects a chip there, to turn it; nothing else.
    if (Viewing() && !EditingChip(world)) {
        selection_.clear();
        bend_.reset();
        if (pixie::Entity chip = ChipAt(world, camera, cursor_)) {
            selection_.push_back(chip.Id());
        }
        return;
    }
    if (EditingChip(world)) {
        if (const auto port = PieceAt(world, camera, cursor_); port && port.Has<Inside>() && port.Get<Inside>().port >= 0) {
            pressed_ = port; movingWallPort_ = port; pressCursor_ = cursor_; dragging_ = false;
            selection_ = {port.Id()};
            return;
        }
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
    // A junction drags all its routes, without changing the electrical endpoints.
    const auto nodeBody = PieceAt(world, camera, cursor_);
    if (!pin && !nodeBody) {
        if (const auto junction = JunctionAt(world, camera, cursor_)) {
            bend_.reset();
            BeginNodeDrag(junction->wires, junction->at);
            return;
        }
    }
    // Authored nodes can be dragged directly without selecting the wire first.
    bend_ = pin || nodeBody ? std::nullopt : BendAt(world, camera, cursor_);
    if (bend_) {
        const std::array wires{bend_->wire};
        BeginNodeDrag(wires, bend_->wire.Get<Wire>().bends[bend_->index]);
        return;
    }
    // Automatic route corners become authored nodes only after an actual drag.
    if (!pin && !nodeBody) {
        pixie::Entity found;
        pxPoint at;
        double nearest = kPinReach;
        world.Each<const Wire, const pixie::Path>([&](pixie::Entity wire, const Wire&, const pixie::Path& path) {
            if (!OnEditableLevel(wire)) return;
            for (std::size_t i = 1; i + 1 < path.points.size(); ++i) {
                const auto a = path.points[i] - path.points[i - 1], b = path.points[i + 1] - path.points[i];
                if (std::abs(a.x * b.y - a.y * b.x) < 1e-6) continue;
                const double distance = Distance(camera.WorldToScreen(path.points[i]), cursor_);
                if (distance <= nearest) { nearest = distance; found = wire; at = path.points[i]; }
            }
        });
        if (found) {
            const std::array wires{found};
            BeginNodeDrag(wires, at);
            return;
        }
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
        // A button is held while the mouse is down on it.
        if (piece.Get<Piece>().kind == PieceKind::Button) {
            HoldButton(piece, true);
        }
        pressPositions_.clear();
        pressWires_.clear();
        const auto selected = Selection(world);
        std::unordered_set<entt::entity> selectedIds;
        for (const pixie::Entity s : selected) {
            pressPositions_.push_back(s.Get<pixie::Transform2D>().position);
            selectedIds.insert(s.Id());
        }
        world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
            const unsigned ends = (selectedIds.contains(wire.from) ? 1u : 0u) | (selectedIds.contains(wire.to) ? 2u : 0u);
            if (!wire.bends.empty() && ends && OnEditableLevel(entity)) {
                pressWires_.push_back({entity, wire.bends, ends});
            }
        });
        return;
    }
    if (pixie::Entity wire = WireAt(world, camera, cursor_)) {
        Select(wire.Id(), shift);
        return;
    }
    if (catalogTool_) {
        command_ = Command{Action::Place, camera.ScreenToWorld(cursor_), std::string(catalogTool_->circuit), catalogTool_->File()};
        return;
    }
    if (templateTool_) {
        command_ = Command{Action::Place, camera.ScreenToWorld(cursor_), templates_[*templateTool_].name, templates_[*templateTool_].path};
        return;
    }
    if (tool_) {
        Checkpoint(world);
        pixie::Entity placed = CreatePiece(world, *tool_, Snap(camera.ScreenToWorld(cursor_)));
        AttachToEditingChip(world, placed);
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
    Checkpoint(world);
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
    AttachToEditingChip(world, CreateWire(world, wiringFrom_, target.piece, target.index, bends_, wiringPin_));
    CancelWiring();
}

void Sandbox::Drag(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    if (!nodeWires_.empty()) {
        if (!dragging_ && Distance(cursor, pressCursor_) < kDragPixels) return;
        if (!dragging_) {
            Checkpoint(world);
            for (const auto& captured : nodeWires_) {
                if (!captured.entity.IsAlive() || !OnEditableLevel(captured.entity)) continue;
                if (const auto index = EnsureWireBend(world, captured.entity, nodeAt_))
                    nodeBends_.push_back({captured.entity, *index});
            }
            dragging_ = true;
        }
        const auto target = Snap(nodeAt_ + (camera.ScreenToWorld(cursor) - camera.ScreenToWorld(pressCursor_)));
        for (const auto& node : nodeBends_) {
            if (!node.wire.IsAlive() || !OnEditableLevel(node.wire)) continue;
            auto& bends = node.wire.Get<Wire>().bends;
            if (node.index >= bends.size()) continue;
            bends[node.index] = target;
            RouteAgain(world, node.wire);
        }
        if (!nodeBends_.empty()) bend_ = nodeBends_.front();
        return;
    }
    if ((!dragging_ && Distance(cursor, pressCursor_) < kDragPixels) || !OnEditableLevel(pressed_)) {
        return;
    }
    if (movingWallPort_) {
        Checkpoint(world);
        dragging_ = true;
        const auto editor = EditingChip(world);
        const auto at = camera.ScreenToWorld(cursor);
        const double scale = editor.Get<Chip>().contentScale;
        const auto center = editor.Get<Chip>().contentCenter;
        MoveChipPin(world, editor, IsOutputPort(movingWallPort_.Get<Piece>().kind), movingWallPort_.Get<Inside>().port, {(at.x - center.x) * scale, (at.y - center.y) * scale});
        return;
    }
    Checkpoint(world);
    // Dragging a button moves it: it is let go.
    if (!dragging_ && pressed_.IsAlive() && pressed_.Get<Piece>().kind == PieceKind::Button) {
        HoldButton(pressed_, false);
    }
    dragging_ = true;
    const pxVec2 moved = camera.ScreenToWorld(cursor) - camera.ScreenToWorld(pressCursor_);
    const std::vector<pixie::Entity> selected = Selection(world);
    // Use the same snapped displacement as the pieces; preserve each bend's local offset.
    const pxVec2 snappedMove = pressPositions_.empty() ? pxVec2(0.0, 0.0)
        : Snap(pressPositions_.front() + moved) - pressPositions_.front();
    for (const DragWire& captured : pressWires_) {
        if (auto* wire = captured.entity.TryGet<Wire>()) {
            wire->bends = captured.bends;
            if (captured.ends == 3) for (pxPoint& bend : wire->bends) bend = bend + snappedMove;
            else if (captured.ends == 1) wire->bends.front() = wire->bends.front() + snappedMove;
            else wire->bends.back() = wire->bends.back() + snappedMove;
        }
    }
    for (std::size_t i = 0; i < selected.size() && i < pressPositions_.size(); ++i) {
        pixie::Entity piece = selected[i];
        auto& transform = piece.Get<pixie::Transform2D>();
        const pxPoint target = pressPositions_[i] + snappedMove;
        if (target != transform.position) {
            transform.position = target;
            if (auto* inside = piece.TryGet<Inside>()) inside->position = target;
            if (const auto editor = EditingChip(world)) editor.Get<Chip>().placed = false;
            world.ResetInterpolation(piece);
            RouteWiresOf(world, piece);
        }
    }
}

void Sandbox::Release(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) {
    if (boxing_ && Distance(cursor, boxStart_) >= kDragPixels) {
        FinishBox(world, camera, cursor);
        if (buildingChip_) {
            const auto a = camera.ScreenToWorld(boxStart_), b = camera.ScreenToWorld(cursor);
            command_ = Command{Action::Build, pxPoint((a.x + b.x) * 0.5, (a.y + b.y) * 0.5), "New chip"};
            command_->bounds = pxRect(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y));
            buildingChip_ = false;
        }
    }
    boxing_ = false;
    boxBase_.clear();
    const auto switches = [&](const Piece& piece) {
        return piece.kind == PieceKind::Power || piece.kind == PieceKind::Clock ||
               (piece.kind == PieceKind::In && !WireInto(world, pressed_, 0) && !pressed_.Has<Inside>());
    };
    // Still over the piece pressed: the top's piece under the cursor, or one inside a chip.
    const auto over = [&] {
        return pressed_.Has<Inside>() ? OnPiece(pressed_, camera.ScreenToWorld(cursor)) : PieceAt(world, camera, cursor).Id() == pressed_.Id();
    };
    if (pressed_.IsAlive() && !dragging_ && pressed_.Get<Piece>().kind == PieceKind::Pinpad && over()) {
        if (const std::optional<int> key = PinpadKeyAt(BoxLocal(pressed_.Get<pixie::Transform2D>(), camera.ScreenToWorld(cursor)))) {
            PressPinpad(pressed_, *key);
        }
    }
    if (pressed_.IsAlive() && !dragging_ && pressed_.Get<Piece>().kind == PieceKind::Keypad && over()) {
        const pxPoint local = BoxLocal(pressed_.Get<pixie::Transform2D>(), camera.ScreenToWorld(cursor));
        if (const std::optional<int> key = KeypadKeyAt(local)) {
            Piece& keypad = pressed_.Get<Piece>();
            keypad.value = keypad.value == *key ? -1 : *key;
            MarkPieceDirty(pressed_);
        }
    }
    if (pressed_.IsAlive() && !dragging_ && switches(pressed_.Get<Piece>()) && over()) {
        Piece& source = pressed_.Get<Piece>();
        source.on = !source.on;
        UpdateLook(pressed_, false);
        MarkPieceDirty(pressed_);
        if (source.kind == PieceKind::Clock) {
            Say(world, source.on ? "The clock runs." : "The clock stops.");
        }
    }
    if (pressed_.IsAlive() && pressed_.Get<Piece>().kind == PieceKind::Button) {
        HoldButton(pressed_, false);
    }
    pressed_ = {};
    movingWallPort_ = {};
    nodeWires_.clear();
    nodeBends_.clear();
    dragging_ = false;
    pressPositions_.clear();
    pressWires_.clear();
}

void Sandbox::DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera) {
    const double pixel = 1.0 / camera.Zoom();
    if (const auto editor = EditingChip(world)) {
        const auto bounds = ChipEditorBounds(editor);
        const std::array corners = {pxPoint(bounds.x, bounds.y), pxPoint(bounds.x + bounds.width, bounds.y),
            pxPoint(bounds.x + bounds.width, bounds.y + bounds.height), pxPoint(bounds.x, bounds.y + bounds.height)};
        for (std::size_t i = 0; i < corners.size(); ++i) Line(shapes, corners[i], corners[(i + 1) % corners.size()], 2.0 * pixel, kSelected);
        for (std::size_t i = 0; i < corners.size(); ++i) {
            Disc(shapes, pixie::ShapeKind::Quad, corners[i], kHandlePixels * pixel * 0.5, kSelected);
            Disc(shapes, pixie::ShapeKind::Quad, pxPoint::Lerp(corners[i], corners[(i + 1) % corners.size()], 0.5), kHandlePixels * pixel * 0.5, kSelected);
        }
    }
    // What is off screen is not drawn.
    const pxRect view = camera.VisibleWorld();
    const std::optional<PinRef> hovered = IsWiring() ? SnapTarget(world, camera, cursor_) : PinAt(world, camera, cursor_);

    // All drawing passes use the same view. Build its pieces once, in the World's existing order,
    // instead of visiting every hidden gate again for boxes, caps, gears, and pins. This list lasts
    // only for this draw call: editing, opening a chip, or changing the camera cannot leave it stale.
    std::vector<pixie::Entity> visible;
    EachPresented<const Piece, const pixie::Transform2D>(world,
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (Shown(entity) && InView(view, piece, transform)) visible.push_back(entity);
        });
    const auto eachVisible = [&](const auto& draw) {
        for (const pixie::Entity entity : visible) {
            draw(entity, entity.Get<Piece>(), entity.Get<pixie::Transform2D>());
        }
    };

    // The boxes the game draws (ports, clocks, chips), under the pins: a closed chip hides its content,
    // an open one shows it through.
    // Revealed chips first, see-through, then the boxes over them, closed chips covering what crosses
    // them.
    for (const int pass : {0, 1, 2}) {
        eachVisible(
            [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
                // On a device's face: its boxes as the face has them, and its switches drawn here, over
                // the device's box, which hides the engine's sprites.
                const auto* inside = entity.TryGet<Inside>();
                const bool face = inside != nullptr && inside->onFace;
                if ((!IsBox(piece.kind) && !(face && piece.kind == PieceKind::Power)) || !Shown(entity) ||
                    !InView(view, piece, transform) || (!panel_.ShowWires() && RoutesOnly(piece.kind))) {
                    return;
                }
                const int order = piece.kind != PieceKind::Chip ? 2 : ChipOpen(entity, camera.Zoom()) ? 0 : 1;
                if (order != pass) {
                    return;
                }
                const pxVec2 half = !face ? BoxHalfSize(piece)
                                          : piece.kind == PieceKind::Power ? FaceHalfSize(piece) * inside->faceScale : FaceHalfSize(piece);
                const double size = std::abs(transform.scale.x);
                pixie::ShapeInstance body;
                body.position = pxPointf(static_cast<float>(transform.position.x), static_cast<float>(transform.position.y));
                body.rotation = static_cast<float>(transform.rotation);
                body.scale = {static_cast<float>(half.x * size), static_cast<float>(half.y * size)};
                const bool high = OutputOf(entity);
                switch (piece.kind) {
                case PieceKind::Chip: {
                    body.color = (ChipOpen(entity, camera.Zoom()) || (entity.Has<Chip>() && entity.Get<Chip>().board)) ? pxColorRgba(26, 31, 46, 70) : pxColorRgba(26, 31, 46, 255);
                    break;
                }
                case PieceKind::Clock:
                    body.color = pxColorRgba(40, 48, 66);
                    break;
                default:
                    body.color = high ? pxColorRgba(150, 120, 40) : pxColorRgba(40, 48, 66);
                    break;
                }
                if (face && piece.kind == PieceKind::Power) {
                    body.color = high ? kHigh : pxColorRgba(60, 70, 96);
                    body.scale = {static_cast<float>(half.x), static_cast<float>(half.y)};
                }
                shapes.Submit(pixie::ShapeKind::Quad, body);
                const pixie::Transform2D upright{transform.position, transform.rotation,
                                                 face && piece.kind == PieceKind::Power ? pxVec2(1.0, 1.0) : transform.scale};
                const std::array corners = {BoxPoint(upright, pxPoint(-half.x, -half.y)), BoxPoint(upright, pxPoint(half.x, -half.y)),
                                            BoxPoint(upright, pxPoint(half.x, half.y)), BoxPoint(upright, pxPoint(-half.x, half.y))};
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    Line(shapes, corners[i], corners[(i + 1) % corners.size()], 1.5 * std::max(size, pixel), kBody);
                }
                if (piece.kind == PieceKind::Probe) {
                    DrawTrace(shapes, entity, piece, transform, std::max(size, pixel));
                }
                if (piece.kind == PieceKind::Keypad) {
                    // Each key a square; the pressed one lit.
                    for (int digit = 0; digit <= 9; ++digit) {
                        const KeyRect key = KeypadKey(digit);
                        pixie::ShapeInstance square;
                        const pxPoint at = BoxPoint(transform, key.center);
                        square.position = pxPointf(static_cast<float>(at.x), static_cast<float>(at.y));
                        square.rotation = static_cast<float>(transform.rotation);
                        square.scale = {static_cast<float>(key.half * size), static_cast<float>(key.half * size)};
                        square.color = piece.value == digit ? kHigh : pxColorRgba(60, 70, 96);
                        shapes.Submit(pixie::ShapeKind::Quad, square);
                    }
                }
                if (piece.kind == PieceKind::Pinpad) {
                    // Each key a square; the one being sent lit.
                    const auto* state = entity.TryGet<PieceState>();
                    for (int key = 0; key <= kPinpadClear; ++key) {
                        const KeyRect rect = PinpadKey(key);
                        pixie::ShapeInstance square;
                        const pxPoint at = BoxPoint(transform, rect.center);
                        square.position = pxPointf(static_cast<float>(at.x), static_cast<float>(at.y));
                        square.rotation = static_cast<float>(transform.rotation);
                        square.scale = {static_cast<float>(rect.half * size), static_cast<float>(rect.half * size)};
                        const bool active = state != nullptr && state->phase > 0 && state->key == key;
                        square.color = active ? kHigh : pxColorRgba(60, 70, 96);
                        shapes.Submit(pixie::ShapeKind::Quad, square);
                    }
                }
                if (piece.kind == PieceKind::Display8) {
                    // Each digit's segments, lit by what has arrived at its inputs.
                    const std::vector<bool> inputs = InputsOf(world, entity);
                    const int digits = DisplayDigits(piece);
                    for (int digit = 0; digit < digits; ++digit) {
                        const pxPoint middle = Display8Digit(digit, digits);
                        for (int segment = 0; segment < 7; ++segment) {
                            const std::array<pxPoint, 2> ends = DisplaySegment(segment);
                            const std::size_t at = static_cast<std::size_t>(digit * 7 + segment);
                            const bool lit = at < inputs.size() && inputs[at];
                            const auto place = [&](pxPoint p) {
                                return BoxPoint(transform, pxPoint(middle.x + p.x * kDisplay8Scale, middle.y + p.y * kDisplay8Scale));
                            };
                            Line(shapes, place(ends[0]), place(ends[1]), 12.0 * size, lit ? kHigh : pxColorRgba(50, 58, 76));
                        }
                    }
                }
                if (piece.kind == PieceKind::Display) {
                    // Each segment lit by what has arrived at its input.
                    const std::vector<bool> inputs = InputsOf(world, entity);
                    for (int segment = 0; segment < 7; ++segment) {
                        const std::array<pxPoint, 2> ends = DisplaySegment(segment);
                        const bool lit = static_cast<std::size_t>(segment) < inputs.size() && inputs[static_cast<std::size_t>(segment)];
                        Line(shapes, BoxPoint(transform, ends[0]), BoxPoint(transform, ends[1]), 6.0 * size,
                             lit ? kHigh : pxColorRgba(50, 58, 76));
                    }
                }
            });
    }

    // The round parts of boxes: a clock's light, and a button's cap, lit while it is down. A batch
    // draws its circles before its quads, so the boxes go first.
    shapes.Flush(camera.MakeView());
    const auto lockSelection = Selection(world);
    if (lockSelection.size() == 1 && lockSelection.front().Has<Chip>()) {
        const auto chip = lockSelection.front();
        if (const auto lock = LockOf(chip, camera)) {
            const double r = lock->radius;
            const auto color = chip.Get<Chip>().locked ? kBody : kHigh;
            Disc(shapes, pixie::ShapeKind::Quad, {lock->at.x, lock->at.y + r * 0.25}, r * 0.55, color);
            const double open = chip.Get<Chip>().locked ? 0.0 : r * 0.4;
            Line(shapes, {lock->at.x - r * 0.4, lock->at.y}, {lock->at.x - r * 0.4, lock->at.y - r * 0.65}, 2 * pixel, color);
            Line(shapes, {lock->at.x - r * 0.4, lock->at.y - r * 0.65}, {lock->at.x + r * 0.4 + open, lock->at.y - r * 0.65}, 2 * pixel, color);
            Line(shapes, {lock->at.x + r * 0.4 + open, lock->at.y - r * 0.65}, {lock->at.x + r * 0.4 + open, lock->at.y}, 2 * pixel, color);
        }
    }
    const pixie::Entity hoveredGear = GearAt(world, camera, cursor_);
    eachVisible(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (piece.kind == PieceKind::Chip && Shown(entity) && InView(view, piece, transform)) {
                // A chip's gear: a disc with eight teeth and a hole, lit under the cursor.
                if (const std::optional<Gear> gear = GearOf(entity, camera)) {
                    const pxColorRgba color = entity.Id() == hoveredGear.Id() ? kHigh : pxColorRgba(150, 158, 176);
                    const double r = gear->radius;
                    Disc(shapes, pixie::ShapeKind::Circle, gear->at, 0.72 * r, color);
                    Disc(shapes, pixie::ShapeKind::Circle, gear->at, 0.3 * r, pxColorRgba(26, 31, 46));
                    for (int tooth = 0; tooth < 8; ++tooth) {
                        const double angle = transform.rotation + tooth * std::numbers::pi / 4.0;
                        pixie::ShapeInstance square;
                        square.position = pxPointf(static_cast<float>(gear->at.x + 0.8 * r * std::cos(angle)),
                                                   static_cast<float>(gear->at.y + 0.8 * r * std::sin(angle)));
                        square.rotation = static_cast<float>(angle);
                        square.scale = {static_cast<float>(0.2 * r), static_cast<float>(0.2 * r)};
                        square.color = color;
                        shapes.Submit(pixie::ShapeKind::Quad, square);
                    }
                }
                return;
            }
            if ((piece.kind != PieceKind::Clock && piece.kind != PieceKind::Button) || !Shown(entity) || !InView(view, piece, transform)) {
                return;
            }
            const double size = std::abs(transform.scale.x);
            const bool high = OutputOf(entity);
            if (piece.kind == PieceKind::Clock) {
                Disc(shapes, pixie::ShapeKind::Circle, transform.position, 8.0 * size, high ? kHigh : kLow);
            } else {
                Disc(shapes, pixie::ShapeKind::Circle, transform.position, 11.0 * size, kBody);
                Disc(shapes, pixie::ShapeKind::Circle, transform.position, 9.0 * size, high ? kHigh : pxColorRgba(60, 70, 96));
            }
        });

    // Pulses on their way: a wire's Path shows its newest change from the start, and what arrived
    // beyond it; the older changes still on it are drawn over it here, each in its value's color.
    EachPresented<const Wire, const WireState, const pixie::Path, const pixie::Transform2D>(world,
        [&](pixie::Entity entity, const Wire&, const WireState& state, const pixie::Path& path, const pixie::Transform2D& transform) {
            if (state.pending.size() < 2 || !Shown(entity) || !panel_.ShowWires()) {
                return;
            }
            const double width = path.width * std::abs(transform.scale.x);
            for (std::size_t i = 0; i + 1 < state.pending.size(); ++i) {
                const std::vector<pxPoint> part = PartOf(path.points, state.pending[i + 1].at, state.pending[i].at);
                for (std::size_t k = 0; k + 1 < part.size(); ++k) {
                    Line(shapes, BoxPoint(transform, part[k]), BoxPoint(transform, part[k + 1]), width,
                         state.pending[i].value ? kHigh : kLow);
                }
            }
        });

    // Every shown piece's pins: a stub ending in a dot (an output) or a ring (an input). Those at the
    // top react to the cursor; those inside an open chip are drawn at its scale.
    eachVisible(
        [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
            if (!Shown(entity) || !InView(view, piece, transform) || (!panel_.ShowWires() && RoutesOnly(piece.kind)) ||
                (entity.Has<Inside>() && entity.Get<Inside>().onFace)) {
                return;
            }
            const bool inner = entity.Has<Inside>();
            const auto* docked = entity.TryGet<Inside>();
            const bool wallPort = docked != nullptr && docked->port >= 0 && ViewedChip(world) != docked->chip;
            const bool ownSpace = IsBox(piece.kind) || piece.kind == PieceKind::Relay || piece.kind == PieceKind::Splitter;
            const double size = inner ? std::abs(transform.scale.x) * (ownSpace ? 1.0 : kSpritePixels / kPieceSize) : 1.0;
            const PieceGeometry geometry = GeometryOf(piece, transform);
            if (piece.kind == PieceKind::Splitter && 2.0 * kSplitterRadius * size * camera.Zoom() >= 10.0) {
                // Each channel's two pins marked in its color, where they meet the circle: rings, which
                // show around the pins' stubs drawn over them.
                for (std::size_t i = 0; i < 2 && i < geometry.inputs.size() && i < geometry.outputs.size(); ++i) {
                    Disc(shapes, pixie::ShapeKind::Ring, geometry.inputs[i].base, 5.0 * size, kChannelColors[i]);
                    Disc(shapes, pixie::ShapeKind::Ring, geometry.outputs[i].base, 5.0 * size, kChannelColors[i]);
                }
            }
            for (std::size_t i = 0; i < geometry.outputs.size(); ++i) {
                if (wallPort && IsOutputPort(piece.kind)) continue;
                const Pin& pin = geometry.outputs[i];
                const bool hot = !inner && SamePin(hovered, PinRef{entity, true, static_cast<int>(i)});
                const pxColorRgba color = OutputOf(entity, i) ? kHigh : kBody;
                Line(shapes, pin.base, pin.end, 2.0 * size, color);
                Disc(shapes, pixie::ShapeKind::Circle, pin.end, (hot ? 6.0 : 3.5) * size, hot ? pxColorRgba(255, 255, 255) : color);
            }
            // What has arrived at its inputs, through the wires' index.
            const std::vector<bool> inputs = ArrivedAtPins(world, entity);
            for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                if (wallPort && IsInputPort(piece.kind)) continue;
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

    // The one chip selected at the top: its resize handle, lit under the cursor.
    if (const std::vector<pixie::Entity> selected = Selection(world); selected.size() == 1 && (!Viewing() || EditingChip(world))) {
        for (const auto handle : ResizeHandles(selected.front(), camera)) {
            const bool hot = resizing_.IsAlive() || Distance(camera.WorldToScreen(handle), cursor_) <= kHandlePixels;
            pixie::ShapeInstance square;
            square.position = pxPointf(static_cast<float>(handle.x), static_cast<float>(handle.y));
            square.scale = {static_cast<float>(kHandlePixels * 0.5 * pixel), static_cast<float>(kHandlePixels * 0.5 * pixel)};
            square.color = hot ? pxColorRgba(255, 255, 255) : kSelected;
            shapes.Submit(pixie::ShapeKind::Quad, square);
        }
    }
    // The selection's outlines.
    for (const pixie::Entity piece : Selection(world)) {
        const PieceGeometry geometry = GeometryOf(piece.Get<Piece>(), piece.Get<pixie::Transform2D>());
        for (std::size_t i = 0; i < geometry.body.size(); ++i) {
            Line(shapes, geometry.body[i], geometry.body[(i + 1) % geometry.body.size()], 2.0 * pixel, kSelected);
        }
    }

    // The selected wires, a line along their routes, and their nodes: a ring each, the selected one
    // filled.
    const std::optional<BendRef> selectedBend = SelectedBend();
    for (const pixie::Entity wire : SelectedWires(world)) {
        if (const auto* path = wire.TryGet<pixie::Path>()) {
            for (std::size_t i = 0; i + 1 < path->points.size(); ++i) {
                Line(shapes, path->points[i], path->points[i + 1], 1.5 * pixel, kSelected);
            }
            for (std::size_t i = 1; i + 1 < path->points.size(); ++i) {
                const auto at = path->points[i];
                const auto& bends = wire.Get<Wire>().bends;
                if (std::any_of(bends.begin(), bends.end(), [&](pxPoint p) { return Distance(p, at) < kJunctionMerge; })) continue;
                Disc(shapes, pixie::ShapeKind::Ring, at, 3.5 * pixel, kSelected);
            }
        }
        const std::vector<pxPoint>& bends = wire.Get<Wire>().bends;
        for (std::size_t i = 0; i < bends.size(); ++i) {
            const bool chosen = selectedBend && selectedBend->wire.Id() == wire.Id() && selectedBend->index == i;
            Disc(shapes, chosen ? pixie::ShapeKind::Circle : pixie::ShapeKind::Ring, bends[i], (chosen ? 6.0 : 5.0) * pixel,
                 chosen ? pxColorRgba(255, 255, 255) : kSelected);
        }
    }

    // Junctions: a small dot of the same size at every zoom where wires meet; under the cursor, each of
    // its wires drawn whole in a color of its own, and the dot larger.
    hoveredJunction_.reset();
    const auto viewport = camera.Viewport();
    const pxVec2 pixels(viewport.width, viewport.height);
    const bool overPanel = Panel::SliderRect(pixels).Contains(cursor_) || Panel::PauseRect(pixels).Contains(cursor_) ||
        Panel::StepRect(pixels).Contains(cursor_) || Panel::WiresRect(pixels).Contains(cursor_) || Panel::SlowRect(pixels).Contains(cursor_);
    const bool canHover = panel_.ShowWires() && !OverHotbar(cursor_) && !OverToolbar(cursor_, pixels.x) && !overPanel &&
        !IsLoadMenuOpen() && !pieceMenu_.IsOpen() && !catalog_.IsOpen() &&
        !(ShowingLesson() && LessonBounds(pixels, lesson_->Cpu8()).Contains(cursor_));
    if (canHover) hoveredJunction_ = JunctionAt(world, camera, cursor_);
    const auto highlightWire = [&](pixie::Entity wire, pxColorRgba color) {
        const auto* path = wire.TryGet<pixie::Path>();
        if (path == nullptr || !path->visible) return;
        const auto line = pixie::PathLine(*path, wire.Has<pixie::Transform2D>() ? wire.Get<pixie::Transform2D>() : pixie::Transform2D{});
        for (std::size_t i = 1; i < line.size(); ++i) Line(shapes, line[i-1], line[i], 3.0 * pixel, color);
    };
    if (hoveredJunction_) {
        for (std::size_t i = 0; i < hoveredJunction_->wires.size(); ++i) highlightWire(hoveredJunction_->wires[i], JunctionColor(i));
    } else if (canHover) {
        auto wire = HoverWireAt(world, camera, cursor_);
        if (!wire) {
            pixie::Entity adapter;
            const auto at = camera.ScreenToWorld(cursor_);
            EachPresented<const Piece, const pixie::Transform2D>(world, [&](pixie::Entity e, const Piece& p, const pixie::Transform2D& t) {
                if ((p.kind == PieceKind::Pack || p.kind == PieceKind::Unpack) && OnView(e) && BodyContains(p, t, at)) adapter = e;
            });
            if (adapter)
                for (const auto candidate : WiresOf(world, adapter))
                    if (WireLanes(world, candidate.Get<Wire>()) > 1) { wire = candidate; break; }
        }
        if (wire) {
            for (const auto lead : BusHighlightWires(world, wire)) {
                highlightWire(lead, JunctionColor(0));
                if (WireLanes(world, wire.Get<Wire>()) > 1) {
                    const auto* path = lead.TryGet<pixie::Path>();
                    if (!path || !path->visible || path->points.empty()) continue;
                    const auto line = pixie::PathLine(*path, lead.Get<pixie::Transform2D>());
                    if (!line.empty()) {
                        Disc(shapes, pixie::ShapeKind::Ring, line.front(), 6.0 * pixel, JunctionColor(0));
                        Disc(shapes, pixie::ShapeKind::Ring, line.back(), 6.0 * pixel, JunctionColor(0));
                    }
                }
            }
        }
    }
    for (const Junction& junction : Junctions(world)) {
        if (!view.Contains(junction.at)) {
            continue;
        }
        const bool hot = hoveredJunction_ && Distance(hoveredJunction_->at, junction.at) <= kJunctionMerge;
        const double radius = kJunctionPixels * 0.5 * (hot ? 1.6 : 1.0);
        Disc(shapes, pixie::ShapeKind::Circle, junction.at, (radius + 1.2) * pixel, pxColorRgba(14, 17, 26));
        Disc(shapes, pixie::ShapeKind::Circle, junction.at, radius * pixel, hot ? pxColorRgba(255, 255, 255) : kBody);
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

    // The wire being drawn, to the input it would end at or to the cursor: it may cross other wires.
    if (IsWiring()) {
        const std::vector<pxPoint> route = Preview(world, camera, hovered);
        const pxColorRgba color(255, 210, 74, 190);
        for (std::size_t i = 0; i + 1 < route.size(); ++i) {
            Line(shapes, route[i], route[i + 1], 3.0, color);
        }
        for (const pxPoint bend : bends_) {
            Disc(shapes, pixie::ShapeKind::Circle, bend, 3.0, color);
        }
    }
}

void Sandbox::DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen) {
    if (catalog_.IsOpen()) {
        catalog_.Draw(screen);
        return;
    }
    // ScreenCanvas batches all shapes before its text. While this modal menu is open, leave the
    // other screen labels out so they cannot be drawn over the menu's background.
    if (pieceMenu_.IsOpen()) {
        pieceMenu_.Draw(screen);
        return;
    }
    // On a narrow window the hotbar and right panel occupy the browser's space. Keep the modal
    // browser readable instead of batching those icons and labels over its background.
    if (IsLoadMenuOpen() && screen.Size().x < 840.0) {
        loadBrowser_.Draw(screen, cursor_);
        return;
    }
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
    // A bus is marked /N at the middle of its longest run, beside it.
    const pixie::TextStyle busStyle{kFont, 13.0, kBody};
    if (panel_.ShowWires()) {
        EachPresented<const Wire, const pixie::Path>(world, [&](pixie::Entity entity, const Wire& wire, const pixie::Path& path) {
            if (path.points.size() < 2 || !Shown(entity) || !panel_.ShowWires()) {
                return;
            }
            const int lanes = WireLanes(world, wire);
            if (lanes < 2 || 8.0 * zoom < 4.0) {
                return;
            }
            std::size_t longest = 0;
            double best = -1.0;
            for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
                const double length = std::hypot(path.points[i + 1].x - path.points[i].x, path.points[i + 1].y - path.points[i].y);
                if (length > best) {
                    best = length;
                    longest = i;
                }
            }
            const pxPoint a = path.points[longest];
            const pxPoint b = path.points[longest + 1];
            const pxPoint at = screen.WorldToScreen(pxPoint::Lerp(a, b, 0.5));
            const std::string text = std::format("/{}", lanes);
            const pxVec2 size = screen.MeasureText(text, busStyle);
            const bool across = std::abs(b.x - a.x) >= std::abs(b.y - a.y);
            const pxPoint place = across ? pxPoint(at.x - size.x * 0.5, at.y - size.y - 8.0) : pxPoint(at.x + 10.0, at.y - size.y * 0.5);
            screen.Rect(pxPoint(place.x - 3.0, place.y - 1.0), pxVec2(size.x + 6.0, size.y + 2.0), kPanel);
            screen.Text(text, place, busStyle);
        });
    }
    EachPresented<const Piece, const pixie::Transform2D>(world, [&](pixie::Entity entity, const Piece& piece, const pixie::Transform2D& transform) {
        if (!Shown(entity) || !InView(onScreen, piece, transform) || (!panel_.ShowWires() && RoutesOnly(piece.kind))) {
            return;
        }
        const double scale = std::abs(transform.scale.x);
        if (piece.kind == PieceKind::Keypad || piece.kind == PieceKind::Display || piece.kind == PieceKind::Pinpad ||
            piece.kind == PieceKind::Display8) {
            // A keypad's digits on its keys and beside its outputs; a display's segments beside its inputs.
            // On a device's face no wire shows: no pin's label; a display's own label at its left. Read
            // there once the face's box is large enough on screen, not the pins.
            const bool face = entity.Has<Inside>() && entity.Get<Inside>().onFace;
            const bool compact = piece.height > 0.0 && (piece.kind == PieceKind::Pinpad || piece.kind == PieceKind::Display8);
            if (face || compact ? FaceHalfSize(piece).y * scale * zoom < 24.0 : kPinPitch * scale * zoom < 12.0) {
                return;
            }
            const PieceGeometry geometry = GeometryOf(piece, transform);
            if (face && (piece.kind == PieceKind::Display || piece.kind == PieceKind::Display8) && !piece.label.empty()) {
                // At the face's scale, as large as its column lets it be.
                const pixie::TextStyle faceStyle{kFont, std::clamp(std::round(36.0 * scale * zoom), 8.0, 24.0), kBody};
                const pxVec2 half = FaceHalfSize(piece);
                const pxPoint at = screen.WorldToScreen(BoxPoint(transform, pxPoint(-half.x, 0.0)));
                const pxVec2 size = screen.MeasureText(piece.label, faceStyle);
                screen.Text(piece.label, pxPoint(at.x - size.x - 12.0, at.y - size.y * 0.5), faceStyle);
            }
            if (compact && !face && !piece.label.empty()) {
                const auto at = screen.WorldToScreen(BoxPoint(transform, {0.0, -BoxHalfSize(piece).y}));
                const auto size = screen.MeasureText(piece.label, label);
                screen.Text(piece.label, {at.x - size.x * 0.5, at.y - size.y - 6.0}, label);
            }
            const auto beside = [&](const Pin& pin, std::string_view text, bool left) {
                if (face || (compact && kPinPitch * scale * zoom < 12.0)) {
                    return;
                }
                const pxPoint at = screen.WorldToScreen(pin.base);
                const pxVec2 size = screen.MeasureText(text, pinStyle);
                screen.Text(text, pxPoint(left ? at.x + 4.0 : at.x - size.x - 4.0, at.y - size.y * 0.5), pinStyle);
            };
            if (piece.kind == PieceKind::Keypad) {
                const pixie::TextStyle keyStyle{kFont, 12.0, pxColorRgba(14, 17, 26)};
                const pixie::TextStyle keyLight{kFont, 12.0, kBody};
                for (int digit = 0; digit <= 9; ++digit) {
                    const std::string text = std::format("{}", digit);
                    const pxPoint at = screen.WorldToScreen(BoxPoint(transform, KeypadKey(digit).center));
                    const pixie::TextStyle& style = piece.value == digit ? keyStyle : keyLight;
                    const pxVec2 size = screen.MeasureText(text, style);
                    screen.Text(text, pxPoint(at.x - size.x * 0.5, at.y - size.y * 0.5), style);
                    if (static_cast<std::size_t>(digit) < geometry.outputs.size()) {
                        beside(geometry.outputs[static_cast<std::size_t>(digit)], text, false);
                    }
                }
            } else if (piece.kind == PieceKind::Pinpad) {
                const pixie::TextStyle keyLight{kFont, compact ? std::clamp(28.0 * scale * zoom, 8.0, 16.0) : 16.0, kBody};
                for (int key = 0; key <= kPinpadClear; ++key) {
                    const std::string text = key <= 9 ? std::format("{}", key) : key == kPinpadOk ? "OK" : "C";
                    const pxPoint at = screen.WorldToScreen(BoxPoint(transform, PinpadKey(key).center));
                    const pxVec2 size = screen.MeasureText(text, keyLight);
                    screen.Text(text, pxPoint(at.x - size.x * 0.5, at.y - size.y * 0.5), keyLight);
                }
                static constexpr std::array<std::string_view, 13> kOutputs = {"0", "1", "2", "3", "4", "5", "6",
                                                                             "7", "8", "9", "K", "CLR", "OK"};
                for (std::size_t i = 0; i < geometry.outputs.size() && i < kOutputs.size(); ++i) {
                    beside(geometry.outputs[i], kOutputs[i], false);
                }
            } else if (piece.kind == PieceKind::Display8) {
                for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                    beside(geometry.inputs[i], std::format("{}{}", i / 7, static_cast<char>('a' + i % 7)), true);
                }
            } else {
                for (std::size_t i = 0; i < geometry.inputs.size(); ++i) {
                    beside(geometry.inputs[i], std::string(1, static_cast<char>('a' + i)), true);
                }
            }
            return;
        }
        if (piece.kind == PieceKind::Chip) {
            const pxVec2 half = BoxHalfSize(piece);
            const double height = 2.0 * half.y * scale * zoom;
            if (height < 18.0) {
                return;
            }
            const pxPoint center = screen.WorldToScreen(transform.position);
            // Its name inside the top of its box, clear of the gear on both sides; above a revealed box
            // at the top, and at the left of the top inside one revealed in another, so the names of
            // chips revealed in chips do not pile up. Smaller where it does not fit, down to 8 pixels,
            // and then cut short.
            std::string name = entity.Has<Chip>() ? entity.Get<Chip>().name : piece.label;
            if (entity.Has<Chip>() && !entity.Get<Chip>().assembly.empty()) name = "Program ROM";
            const bool above = (ChipOpen(entity, zoom) || (entity.Has<Chip>() && entity.Get<Chip>().board)) && !entity.Has<Inside>();
            const bool left = ChipOpen(entity, zoom) && entity.Has<Inside>();
            const double width = 2.0 * half.x * scale * zoom;
            const double gear = GearPixels(height);
            const double room = above ? width
                                      : left ? width - 8.0 - (gear > 0.0 ? 2.0 * gear + 6.0 : 0.0)
                                             : width - 8.0 - (gear > 0.0 ? 2.0 * (2.0 * gear + 6.0) : 0.0);
            pixie::TextStyle style = nameStyle;
            pxVec2 size = screen.MeasureText(name, style);
            while (size.x > room && style.size > 8.0) {
                style.size -= 1.0;
                size = screen.MeasureText(name, style);
            }
            while (size.x > room && name.size() > 4) {
                name.erase(name.size() - (name.ends_with("..") ? 3 : 1));
                name += "..";
                size = screen.MeasureText(name, style);
            }
            if (size.x <= room) {
                const double y = above ? center.y - height * 0.5 - size.y - 4.0 : center.y - height * 0.5 + 4.0;
                const double x = left ? center.x - width * 0.5 + 12.0 : center.x - size.x * 0.5;
                screen.Text(name, pxPoint(x, y), style);
            }
            if (ChipOpen(entity, zoom) || kPinPitch * scale * zoom < 12.0) {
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
        // A switch on a device's face: its face's box, its transform's scale already the face's.
        const bool faceSwitch = piece.kind == PieceKind::Power && entity.Has<Inside>() && entity.Get<Inside>().onFace;
        const double tall = faceSwitch     ? 2.0 * FaceHalfSize(piece).y * entity.Get<Inside>().faceScale * zoom
                            : IsBox(piece.kind) ? 2.0 * BoxHalfSize(piece).y * scale * zoom
                                                : (piece.kind == PieceKind::Relay ? 2.0 * kRelayRadius * scale : kSpritePixels * scale) * zoom;
        const bool lessonPort = lesson_ && !entity.Has<Inside>() && (piece.kind == PieceKind::In || piece.kind == PieceKind::Out);
        if (tall < (lessonPort ? 6.0 : 12.0)) {
            return;
        }
        const pxPoint center = screen.WorldToScreen(transform.position);
        const pxVec2 size = screen.MeasureText(piece.label, pinStyle);
        // Inside a port's box, which sits a pin's pitch from the next; under anything else.
        const bool port = piece.kind == PieceKind::In || piece.kind == PieceKind::Out;
        const bool boardDisplay = piece.kind == PieceKind::Display8 && piece.height > 0.0 && !faceSwitch;
        if (lessonPort && (tall < 13 || size.x + 4 > BoxHalfSize(piece).x * 2 * scale * zoom)) {
            const double offset = (BoxHalfSize(piece).x + kStub) * scale * zoom + 4;
            const double x = piece.kind == PieceKind::In ? center.x - offset - size.x : center.x + offset;
            screen.Text(piece.label, {x, center.y - size.y * 0.5}, pinStyle);
        } else {
            const bool above = boardDisplay || piece.kind == PieceKind::Lamp;
            const double y = port ? center.y - size.y * 0.5 : above ? center.y - tall * 0.5 - size.y - 8.0 : center.y + tall * 0.5 + 3.0;
            screen.Text(piece.label, pxPoint(center.x - size.x * 0.5, y), pinStyle);
        }
    });

    // Inside a chip, the trail under the panel: the circuit, then each chip entered, the last the one
    // on view; a click on another goes back out to it.
    crumbs_.clear();
    if (Viewing()) {
        const pxRect under = Panel::BinaryRect(0);
        pxPoint at(under.x, under.y + under.height + 12.0);
        const pixie::TextStyle crumbStyle{kFont, 13.0, kBody};
        const pixie::TextStyle hereStyle{kFont, 13.0, kHigh};
        const pixie::TextStyle hotStyle{kFont, 13.0, kSelected};
        std::vector<std::string> names = {"circuit"};
        for (const entt::entity id : path_) {
            const pixie::Entity chip = world.Wrap(id);
            names.push_back(chip.Has<Chip>() ? chip.Get<Chip>().name : std::string("chip"));
        }
        const std::string hint = EditingChip(world) ? "   Editing  ·  E: lock  ·  Save or Finish chip" : "   E: unlock this instance  ·  Esc: back  ·  read-only";
        double width = screen.MeasureText(hint, small).x;
        for (std::size_t i = 0; i < names.size(); ++i) {
            width += screen.MeasureText(names[i], crumbStyle).x + (i + 1 < names.size() ? screen.MeasureText("  >  ", crumbStyle).x : 0.0);
        }
        const double tall = screen.MeasureText("circuit", crumbStyle).y;
        screen.Rect(pxPoint(at.x - 8.0, at.y - 5.0), pxVec2(width + 16.0, tall + 10.0), kPanel);
        for (std::size_t i = 0; i < names.size(); ++i) {
            const bool here = i + 1 == names.size();
            const pxVec2 size = screen.MeasureText(names[i], crumbStyle);
            const pxRect r(at.x - 2.0, at.y - 4.0, size.x + 4.0, size.y + 8.0);
            const bool hot = !here && cursor_.x >= r.x && cursor_.x <= r.x + r.width && cursor_.y >= r.y && cursor_.y <= r.y + r.height;
            screen.Text(names[i], at, here ? hereStyle : (hot ? hotStyle : crumbStyle));
            at.x += size.x;
            if (!here) {
                crumbs_.push_back(r);
                screen.Text("  >  ", at, small);
                at.x += screen.MeasureText("  >  ", crumbStyle).x;
            }
        }
        screen.Text(hint, pxPoint(at.x, at.y + 1.0), small);
    }

    // The hotbar, on the left: the pieces, or the templates (Tab), with the page's name under it.
    const pxRect bar = HotbarRect();
    screen.Rect(pxPoint(bar.x - 6.0, bar.y - 6.0), pxVec2(bar.width + 12.0, bar.height + 34.0), kPanel);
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
            } else if (kind == PieceKind::Splitter) {
                // A ring with its two channels' pins: red across, blue down.
                const pxPoint middle(r.x + r.width * 0.5, r.y + r.height * 0.5);
                ScreenDot(screen, middle, 10.0, kBody);
                ScreenDot(screen, middle, 8.0, slotColor);
                ScreenDot(screen, pxPoint(middle.x - 9.0, middle.y), 3.0, kChannelColors[0]);
                ScreenDot(screen, pxPoint(middle.x + 9.0, middle.y), 3.0, kChannelColors[0]);
                ScreenDot(screen, pxPoint(middle.x, middle.y - 9.0), 3.0, kChannelColors[1]);
                ScreenDot(screen, pxPoint(middle.x, middle.y + 9.0), 3.0, kChannelColors[1]);
            } else if (IsBox(kind)) {
                // Ports, the clock, the keypad, and the display: a small box with its name.
                const std::string_view tag = kind == PieceKind::In      ? "IN"
                                             : kind == PieceKind::Out    ? "OUT"
                                             : kind == PieceKind::Keypad ? "KEY"
                                             : kind == PieceKind::Display ? "7SEG"
                                             : kind == PieceKind::Button  ? "BTN"
                                             : kind == PieceKind::Probe   ? "PRB"
                                             : kind == PieceKind::Pinpad  ? "PIN"
                                             : kind == PieceKind::Display8 ? "NUM"
                                             : kind == PieceKind::Pack    ? ">BUS"
                                             : kind == PieceKind::Unpack  ? "BUS>"
                                                                          : "CLK";
                screen.Rect(pxPoint(r.x + 4.0, r.y + 10.0), pxVec2(r.width - 8.0, r.height - 16.0), pxColorRgba(60, 70, 96));
                const pixie::TextStyle tagStyle{kFont, 9.0, kBody};
                const pxVec2 size = screen.MeasureText(tag, tagStyle);
                screen.Text(tag, pxPoint(r.x + (r.width - size.x) * 0.5, r.y + 10.0 + (r.height - 16.0 - size.y) * 0.5), tagStyle);
            } else {
                screen.Sprite(IconImage(kind, 32), pxPoint(r.x + 4.0, r.y + 4.0), pxVec2(r.width - 8.0, r.height - 8.0),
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
                const pxVec2 nameSize = screen.MeasureText(shortName, tiny);
                screen.Text(shortName, pxPoint(r.x + (r.width - nameSize.x) * 0.5, r.y + 16.0), tiny);
                // The 32-pixel slot fits its shortcut and name. Pin counts stay in SlotLabel's
                // hover tooltip; a third text line would overflow into the next chip's slot.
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
    screen.Text(pageName, pxPoint(bar.x, bar.y + bar.height + 4.0), small);
    LabButton(screen, CatalogButton(screen.Size()), "Catalog", cursor_, true);
    if (hoveredSlot) {
        const std::string name = SlotLabel(*hoveredSlot);
        if (!name.empty()) {
            const pxVec2 size = screen.MeasureText(name, label);
            const pxRect r = SlotRect(*hoveredSlot);
            const pxPoint at(bar.x + bar.width + 14.0, r.y + (r.height - size.y) * 0.5);
            screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
            screen.Text(name, at, label);
        }
    }

    // Content groups and portable packages share a bounded, modal scrolling browser.
    if (IsLoadMenuOpen()) loadBrowser_.Draw(screen, cursor_);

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
    const auto viewWidth = screen.Size().x;
    const std::optional<Action> hoveredButton = ButtonAt(cursor_, viewWidth);
    const pxRect first = ButtonRect(Action::Delete, viewWidth);
    const pxRect end = ButtonRect(Action::RevealAll, viewWidth);
    screen.Rect(pxPoint(first.x - 6.0, first.y - 6.0), pxVec2(end.x + end.width - first.x + 12.0,
        end.y + end.height - first.y + 12.0), kPanel);
    for (const Action action : kActions) {
        const pxRect r = ButtonRect(action, viewWidth);
        const bool enabled = Enabled(world, action);
        screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height),
                    hoveredButton == action && enabled ? pxColorRgba(60, 70, 96) : pxColorRgba(30, 36, 52));
        const pixie::TextStyle style{kFont, r.width < 68 ? 11.0 : 13.0, enabled ? pxColorRgba(236, 238, 245) : kDim};
        bool allOpen = !world.Registry().storage<Chip>().empty();
        if (action == Action::RevealAll) world.Each<const Chip>([&](pixie::Entity, const Chip& c) { allOpen = allOpen && c.revealed; });
        const std::string_view buttonName = action == Action::RevealAll && allOpen ? "Close all"
            : action == Action::Build && EditingChip(world) ? "Finish chip" : ActionName(action);
        const pxVec2 size = screen.MeasureText(buttonName, style);
        screen.Text(buttonName, pxPoint(r.x + (r.width - size.x) * 0.5, r.y + (r.height - size.y) * 0.5), style);
    }
    if (hoveredButton) {
        const std::string_view hint = ActionHint(*hoveredButton);
        const pxVec2 size = screen.MeasureText(hint, small);
        const pxRect r = ButtonRect(*hoveredButton, viewWidth);
        const pxPoint at(std::max(8.0, std::min(r.x, viewWidth - size.x - 12)), end.y + end.height + 12.0);
        screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
        screen.Text(hint, at, small);
    }

    // The chosen template's name beside the cursor, where a click would place it.
    if ((templateTool_ || catalogTool_) && !OverHotbar(cursor_) && !OverToolbar(cursor_, viewWidth) && !IsWiring()) {
        screen.Text(catalogTool_ ? catalogTool_->title : std::string_view(templates_[*templateTool_].name),
                    pxPoint(cursor_.x + 14.0, cursor_.y + 10.0), label);
    }

    // The chosen piece under the cursor, faint, where a click would place it.
    if (tool_ && !OverHotbar(cursor_) && !OverToolbar(cursor_, viewWidth) && !IsWiring()) {
        const pxPoint world0 = screen.ScreenToWorld(cursor_);
        const pxPoint at = screen.WorldToScreen(Snap(world0));
        if (*tool_ == PieceKind::Splitter) {
            screen.Ring(at, kSplitterRadius * zoom, pxColorRgba(222, 228, 240, 110));
        } else if (*tool_ == PieceKind::Relay) {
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

    if (ShowWelcome(world, view)) {
        const double x = view.x * 0.5 - 32, y = view.y * 0.5;
        const auto centered = [&](std::string_view text, double top, double size, pxColorRgba color) {
            const pixie::TextStyle style{kFont, size, color};
            screen.Text(text, {x - screen.MeasureText(text, style).x * 0.5, top}, style);
        };
        centered("Start with a signal", y - 84, 25, {220, 230, 240});
        centered("Choose a switch and a lamp from the left.", y - 38, 14, {167, 186, 203});
        centered("Click a solid dot, then a ring to wire them.", y - 15, 14, {167, 186, 203});
        centered("Press Space to run and click the switch.", y + 8, 14, {167, 186, 203});
        LabButton(screen, WelcomeButton(view, true), "Try first light", cursor_, true);
        LabButton(screen, WelcomeButton(view, false), "Browse catalog", cursor_, false);
    }

    // The template's name being typed, in the middle of the view.
    if (chipSaveChoice_) {
        screen.Rect({view.x * 0.5 - 200.0, view.y * 0.5 - 56.0}, {400.0, 112.0}, kPanel);
        screen.Text("Save this chip", {view.x * 0.5 - 178.0, view.y * 0.5 - 38.0}, label);
        const std::array<std::string_view, 3> options = {"Overwrite", "Create new", "Cancel"};
        for (int i = 0; i < 3; ++i) {
            const auto rect = ChipSaveButtonRect(i, view);
            const bool enabled = i != 0 || (!savingChip_.Get<Chip>().documentPath.empty() && std::filesystem::exists(savingChip_.Get<Chip>().documentPath));
            screen.Rect({rect.x, rect.y}, {rect.width, rect.height}, enabled ? pxColorRgba(56, 66, 90) : pxColorRgba(28, 32, 44));
            const pixie::TextStyle style{kFont, 13.0, enabled ? kBody : pxColorRgba(80, 88, 104)};
            screen.Text(options[static_cast<std::size_t>(i)], {rect.x + 12.0, rect.y + 8.0}, style);
        }
    }
    if (naming_) {
        const pixie::TextStyle style{kFont, 16.0, pxColorRgba(236, 238, 245)};
        const std::string line = (labelling_ ? "Label: " : (namingChip_ ? "Chip name: " : namingSave_ ? "Save as: " : "Template name: ")) + *naming_ + "_";
        const std::string_view hint = "letters, digits, spaces, -  ·  Enter saves  ·  Esc cancels";
        const pxVec2 size = screen.MeasureText(line, style);
        const pxVec2 hintSize = screen.MeasureText(hint, small);
        const double width = std::max({size.x, hintSize.x, 320.0}) + 32.0;
        const pxPoint at((view.x - width) * 0.5, view.y * 0.5 - 40.0);
        screen.Rect(at, pxVec2(width, size.y + hintSize.y + 40.0), kPanel);
        screen.Text(line, pxPoint(at.x + 16.0, at.y + 14.0), style);
        screen.Text(hint, pxPoint(at.x + 16.0, at.y + 24.0 + size.y), small);
    }
    // A hovered junction says what each of its wires joins, in its color.
    if (hoveredJunction_) {
        std::vector<std::string> lines;
        for (const pixie::Entity wire : hoveredJunction_->wires) {
            lines.push_back(DescribeWire(world, wire));
        }
        double width = 0.0;
        double height = 0.0;
        for (const std::string& line : lines) {
            const pxVec2 size = screen.MeasureText(line, small);
            width = std::max(width, size.x);
            height += size.y + 4.0;
        }
        const pxPoint at(cursor_.x + 18.0, cursor_.y + 14.0);
        screen.Rect(pxPoint(at.x - 8.0, at.y - 6.0), pxVec2(width + 30.0, height + 10.0), kPanel);
        double y = at.y;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            ScreenDot(screen, pxPoint(at.x + 3.0, y + 7.0), 3.5, JunctionColor(i));
            screen.Text(lines[i], pxPoint(at.x + 14.0, y), small);
            y += screen.MeasureText(lines[i], small).y + 4.0;
        }
    }
    panel_.Draw(world, screen);
    if (ShowingLesson() && !naming_ && !chipSaveChoice_) {
        screen.FlushLayer();
        DrawLesson(world, screen, *lesson_, cpuRunning);
    }
    if (!message_.empty()) {
        const pixie::TextStyle style{kFont, 16.0, pxColorRgba(255, 236, 170)};
        const pxVec2 size = screen.MeasureText(message_, style);
        const pxPoint at((view.x - size.x) * 0.5, view.y - 90.0);
        screen.Rect(pxPoint(at.x - 12.0, at.y - 8.0), pxVec2(size.x + 24.0, size.y + 16.0), kPanel);
        screen.Text(message_, at, style);
    }
    const double helpX = HotbarRect().x + HotbarRect().width + 24.0;
    if (IsWiring()) {
        screen.Text("Click empty space to bend the wire, a lit ring to end it; Esc or right click cancels.", pxPoint(helpX, view.y - 28.0),
                    small);
    } else if (EditingChip(world)) {
        screen.Text("Drag a port to any wall  ·  drag an edge or corner to resize  ·  R/F turn or mirror the selection  ·  L label",
                    pxPoint(helpX, view.y - 44.0), small);
        screen.Text("Place and wire pieces as usual  ·  Save or Finish chip to save  ·  Esc or the trail goes back without discarding edits",
                    pxPoint(helpX, view.y - 28.0), small);
    } else if (!Viewing()) {
        if (lesson_ && showLesson_) {
            screen.Text(lesson_->detail, {helpX, view.y - 48}, {kFont, 13.0, {106, 221, 195}});
        } else {
            screen.Text(view.x >= 820 ? "1–9  Choose a piece    ·    Click to place    ·    Dot to ring to wire    ·    Esc  Drop tool    ·    Tab  My templates"
                                     : "1–9  Pieces    ·    Dot to ring to wire    ·    Esc  Drop tool", {helpX, view.y - 44}, small);
        }
        screen.Text(view.x >= 820 ? "C  Catalog    ·    Space  Run / pause    ·    .  Step    ·    Home  Frame circuit    ·    Ctrl+S  Save    ·    Ctrl+O  Load"
                                  : "C  Catalog    ·    Space  Run / pause    ·    Home  Frame circuit", {helpX, view.y - 28}, small);
    }
}
