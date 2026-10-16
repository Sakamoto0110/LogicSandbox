#pragma once

#include "Library.hpp"
#include "Pieces.hpp"
#include "Saves.hpp"

#include "pixie/Camera2D.hpp"
#include "pixie/Input.hpp"
#include "pixie/ShapeRenderer.hpp"
#include "pixie/runtime/Entity.hpp"

#include <pixie/pxRect.hpp>

#include <array>
#include <filesystem>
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

// What the toolbar's buttons do, left to right, and then placing a template, which no button does.
enum class Action { Delete, Copy, Paste, Template, Explode, New, Save, Load, Place };
// The toolbar's buttons: every action before Place.
inline constexpr int kActionCount = 8;

// What the player asks of the project, which owns the component types that saving, loading, copying,
// pasting, and making and placing templates need. `at` is where Ctrl + V pastes or a template goes, in
// world units; the Paste button gives none. `name` is a new template's or a save's; `file` the
// template to place; `save` the saved circuit to load (at `at`, when it is a part).
struct Command {
    Action action = Action::Save;
    std::optional<pxPoint> at;
    std::string name;
    std::filesystem::path file;
    std::optional<SaveInfo> save;
};

// What the hotbar shows: the pieces, or the player's templates (Tab switches).
enum class Page { Pieces, Templates };

// What the player does with the circuit: the hotbar, the toolbar, placing pieces, selecting them (by
// click or with a box) and moving them, turning and mirroring them, wiring outputs to inputs through
// bends, selecting and removing wires and their bends, and switching sources. It reads the host's
// input before each step, as the Project's BeforeStep, and draws the pins, the selection, the box,
// and the wire being drawn over the World, and the hotbar, the toolbar, and messages on the screen
// layer.
class Sandbox {
public:
    // The hotbar's pieces, top to bottom; keys 1 to 9 choose the first nine. On the Templates page, the
    // first nine slots hold the first nine templates by name, and the tenth (key 0) opens a menu of all.
    static constexpr int kHotbarCount = 14;
    static constexpr std::array<PieceKind, kHotbarCount> kHotbar = {
        PieceKind::Power, PieceKind::Lamp, PieceKind::And,   PieceKind::Or, PieceKind::Not, PieceKind::Xor, PieceKind::Nand,
        PieceKind::Nor,   PieceKind::Xnor, PieceKind::Buf,   PieceKind::Relay, PieceKind::In, PieceKind::Out,
        PieceKind::Clock};
    // A hotbar slot, in view pixels.
    static pxRect SlotRect(int index);
    // A toolbar button, in view pixels, along the top beside the hotbar.
    static pxRect ButtonRect(Action action);
    // The Templates page's slot that opens the menu of all templates, and the rows of that menu, in
    // view pixels, beside the hotbar under the toolbar.
    static constexpr int kMenuSlot = 9;
    static pxRect MenuRowRect(int index);
    // A pin, or a selected wire's bend, is clicked within this many view pixels of it, at any zoom.
    static constexpr double kPinReach = 10.0;
    // On a piece's body, a pin is clicked only within this many view pixels of its end.
    static constexpr double kPinOnEnd = 4.0;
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
    // While the player types a new template's name, or a piece's label (L): what is typed so far.
    bool IsNaming() const { return naming_.has_value(); }
    const std::string& TypedName() const;
    // The longest name a template takes.
    static constexpr std::size_t kNameLength = 32;

    // The player's templates, by name, as the project last read them; and whether the Sandbox wants
    // them read again (the page was just shown), once.
    const std::vector<TemplateInfo>& Templates() const { return templates_; }
    void SetTemplates(std::vector<TemplateInfo> templates);
    bool TakeTemplatesWanted();
    // The player's saved circuits, as the project last read them, for the Load menu; and whether the
    // Sandbox wants them read again (the menu was just opened), once.
    const std::vector<SaveInfo>& Saves() const { return saves_; }
    void SetSaves(std::vector<SaveInfo> saves) { saves_ = std::move(saves); }
    bool TakeSavesWanted();
    // Whether the open menu is the Load menu's saves rather than the templates.
    bool IsLoadMenuOpen() const { return menuOpen_ && loadMenu_; }
    Page CurrentPage() const { return page_; }
    bool IsMenuOpen() const { return menuOpen_; }
    // The chosen template, by its place in Templates(), when one is.
    std::optional<std::size_t> TemplateTool() const { return templateTool_; }
    // What a hovered hotbar slot says: a piece's name, or a template's with its inputs and outputs, and
    // its key; empty for an empty slot.
    std::string SlotLabel(int slot) const;

    // The copied pieces and wires, as WriteEntities wrote them; empty before the first copy.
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
    void ChooseTemplate(std::size_t index);
    // Puts the chosen piece or template down.
    void DropTool();
    bool HasTool() const { return tool_ || templateTool_; }
    // A click on hotbar slot `slot`, or its key.
    void PickSlot(int slot);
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
    // Types a template's name or a label from the keys: letters (Shift for capitals), digits, space,
    // and -; Backspace erases, Enter makes the template or sets the label, Esc gives up. The engine's
    // input has no typed text, so the keys stand for the characters of a US layout.
    void TypeName(pixie::World& world, const pixie::Input& input);
    // Takes the selected chips apart into their loose pieces, and selects those.
    void ExplodeSelection(pixie::World& world);
    // Whether an entity shows: at the top, or inside a chip open on screen.
    static bool Shown(pixie::Entity entity);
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
    Page page_ = Page::Pieces;
    std::vector<TemplateInfo> templates_;
    bool templatesWanted_ = false;
    std::optional<std::size_t> templateTool_;
    bool menuOpen_ = false;
    // The open menu lists the saves (Load), not the templates.
    bool loadMenu_ = false;
    std::vector<SaveInfo> saves_;
    bool savesWanted_ = false;
    // Where a part loads: the middle of the view when the Load menu opened, in world units.
    pxPoint loadAt_;
    // The middle of the view, in world units, as of the last Update.
    pxPoint viewMiddle_;
    // The name being typed is a save's, not a template's; the last save's name comes back.
    bool namingSave_ = false;
    std::string lastSave_;
    // Pieces and wires.
    std::vector<entt::entity> selection_;
    std::optional<BendRef> bend_;
    pixie::Entity wiringFrom_;
    int wiringPin_ = 0;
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
    // The piece whose label is typed; none while a template's name is.
    pixie::Entity labelling_;
    std::string clipboard_;
    pxPoint cursor_;
    std::string message_;
    double messageUntil_ = 0.0;
};
