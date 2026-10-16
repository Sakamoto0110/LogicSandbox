#pragma once

#include "Pieces.hpp"

#include "pixie/Camera2D.hpp"
#include "pixie/Input.hpp"
#include "pixie/ShapeRenderer.hpp"
#include "pixie/runtime/Entity.hpp"

#include <pixie/pxRect.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pixie {
class ScreenCanvas;
class World;
}

// A pin under the cursor: a piece's output, or one of its inputs.
struct PinRef {
    pixie::Entity piece;
    bool output = false;
    int index = 0;
};

// One of a wire's bends: the wire, and the bend's place in its list.
struct BendRef {
    pixie::Entity wire;
    std::size_t index = 0;
};

// What the toolbar's buttons do, left to right.
enum class Action { Delete, Copy, Paste, Template, Save, Load };
inline constexpr int kActionCount = 6;

// What the player asks of the project, which owns the component types that saving, loading, copying,
// pasting, and making templates need. `at` is where Ctrl + V pastes, in world units; the Paste button
// gives none. `name` is a new template's.
struct Command {
    Action action = Action::Save;
    std::optional<pxPoint> at;
    std::string name;
};

// What the player does with the circuit: the hotbar, the toolbar, placing pieces, selecting them (by
// click or with a box) and moving them, turning and mirroring them, wiring outputs to inputs through
// bends, selecting and removing wires and their bends, and switching sources. It reads the host's
// input before each step, as the Project's BeforeStep, and draws the pins, the selection, the box,
// and the wire being drawn over the World, and the hotbar, the toolbar, and messages on the screen
// layer.
class Sandbox {
public:
    // The hotbar's pieces, top to bottom; keys 1 to 9 choose the first nine.
    static constexpr std::array<PieceKind, kPieceKindCount> kHotbar = {
        PieceKind::Power, PieceKind::Lamp, PieceKind::And, PieceKind::Or,  PieceKind::Not,  PieceKind::Xor,
        PieceKind::Nand,  PieceKind::Nor,  PieceKind::Xnor, PieceKind::Buf, PieceKind::Relay};
    // A hotbar slot, in view pixels.
    static pxRect SlotRect(int index);
    // A toolbar button, in view pixels, along the top beside the hotbar.
    static pxRect ButtonRect(Action action);
    // A pin, or a selected wire's bend, is clicked within this many view pixels of it, at any zoom.
    static constexpr double kPinReach = 10.0;
    // A wire is clicked within this many view pixels of its route.
    static constexpr double kWireReach = 6.0;
    // While wiring, the wire snaps to a valid input within this many view pixels.
    static constexpr double kSnapReach = 18.0;
    // Pieces and bends are placed on a grid of this many world units.
    static constexpr double kGrid = 16.0;

    // Forgets what pointed into the World, which is being built again.
    void Reset();

    // Reads the input before a step: the hotbar, the keys, and the mouse.
    void Update(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input);
    // Tells the player a lamp lit.
    void LampLit(pixie::World& world);
    // Shows `message` to the player for a few seconds.
    void Say(pixie::World& world, std::string message);

    // What the player asked of the project in the last Update, once.
    std::optional<Command> TakeCommand();
    // Selects exactly `entities`, as after a paste.
    void SelectOnly(std::span<const pixie::Entity> entities);
    // The copied pieces and wires, as WriteEntities wrote them; empty before the first copy.
    // While the player types a new template's name: what is typed so far.
    bool IsNaming() const { return naming_.has_value(); }
    const std::string& TypedName() const;
    // The longest name a template takes.
    static constexpr std::size_t kNameLength = 32;

    const std::string& Clipboard() const { return clipboard_; }
    void SetClipboard(std::string text) { clipboard_ = std::move(text); }

    void DrawOverlay(pixie::World& world, pixie::ShapeRenderer& shapes, const pixie::Camera2D& camera);
    void DrawScreen(pixie::World& world, pixie::ScreenCanvas& screen);

    // For tests and drawing.
    std::optional<PieceKind> Tool() const { return tool_; }
    bool IsWiring() const { return wiringFrom_.IsAlive(); }
    const std::vector<pxPoint>& Bends() const { return bends_; }
    // The selected pieces, and the selected wires.
    std::vector<pixie::Entity> Selection(pixie::World& world) const;
    std::vector<pixie::Entity> SelectedWires(pixie::World& world) const;
    // The selected bend, of a selected wire, if any.
    std::optional<BendRef> SelectedBend() const;
    const std::string& Message() const { return message_; }

    // The pin whose end lies within kPinReach view pixels of `cursor`, the nearest.
    static std::optional<PinRef> PinAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The piece whose body lies under `cursor`, the newest.
    static pixie::Entity PieceAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The wire whose route passes within kWireReach view pixels of `cursor`, the nearest.
    static pixie::Entity WireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    static pxPoint Snap(pxPoint world);

private:
    void ChooseTool(PieceKind kind);
    void CancelWiring();
    void Press(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input);
    void Finish(pixie::World& world, const PinRef& target);
    void Drag(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    void Release(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    void Keys(pixie::World& world, const pixie::Camera2D& camera, const pixie::Input& input);
    // Does a toolbar button's action: Delete here, the others through a Command.
    void Act(pixie::World& world, Action action, std::optional<pxPoint> at);
    // Whether a button has something to act on; a dimmed one says so when clicked.
    bool Enabled(pixie::World& world, Action action) const;
    // Removes the selected bend alone; without one, the selected wires and pieces.
    void DeleteSelection(pixie::World& world);
    // Types a template's name from the keys: letters (Shift for capitals), digits, space, and -;
    // Backspace erases, Enter makes the template, Esc gives up. The engine's input has no typed text,
    // so the keys stand for the characters of a US layout.
    void TypeName(pixie::World& world, const pixie::Input& input);
    // Selects what the box from boxStart_ to `cursor` holds: the pieces whose centers are in it, and
    // the wires whose two ends are then selected.
    void FinishBox(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // Adds `id` to the selection, or with `shift` toggles it; false when it left the selection.
    bool Select(entt::entity id, bool shift);
    // Removes the wire into the input under the cursor, if it has one.
    void Unwire(pixie::World& world, const pixie::Camera2D& camera);
    // The bend of a selected wire within kPinReach view pixels of `cursor`, the nearest.
    std::optional<BendRef> BendAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) const;
    // The valid input nearest the cursor within kSnapReach, while wiring.
    std::optional<PinRef> SnapTarget(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The route the wire being drawn would take to `target`, or to the cursor.
    std::vector<pxPoint> Preview(pixie::World& world, const pixie::Camera2D& camera, const std::optional<PinRef>& target) const;
    // Whether a wire being drawn may end at `input`.
    bool Accepts(pixie::World& world, const PinRef& input);

    std::optional<PieceKind> tool_;
    // Pieces and wires.
    std::vector<entt::entity> selection_;
    std::optional<BendRef> bend_;
    pixie::Entity wiringFrom_;
    std::vector<pxPoint> bends_;
    // A press on a piece: where, and where the selection was, until it is released.
    pixie::Entity pressed_;
    pxPoint pressCursor_;
    std::vector<pxPoint> pressPositions_;
    bool dragging_ = false;
    // A box being dragged from empty space: where it started, in view pixels, and the selection it
    // adds to (empty without Shift).
    bool boxing_ = false;
    pxPoint boxStart_;
    std::vector<entt::entity> boxBase_;
    std::optional<Command> command_;
    std::optional<std::string> naming_;
    std::string clipboard_;
    pxPoint cursor_;
    std::string message_;
    double messageUntil_ = 0.0;
};
