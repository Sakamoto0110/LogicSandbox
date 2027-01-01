#pragma once

#include "CircuitWorld.hpp"
#include "Catalog.hpp"

#include "Library.hpp"
#include "LoadBrowser.hpp"
#include "PieceMenu.hpp"
#include "Panel.hpp"
#include "Pieces.hpp"
#include "Saves.hpp"
#include "Wires.hpp"

#include "pixie/render/2d/Camera2D.hpp"
#include "pixie/platform/Input.hpp"
#include "pixie/render/2d/ShapeRenderer.hpp"
#include "pixie/runtime/Entity.hpp"
#include "pixie/runtime/Transform2D.hpp"

#include <pixie/pxRect.hpp>

#include <array>
#include <functional>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>
#include <utility>

namespace pixie {
class ScreenCanvas;
class World;
}

// Where the camera looks, and how near: the view to come back to out of a chip.
struct Framing {
    pxPoint center;
    double zoom = 1.0;
};

// A chip's gear, at the top right inside its box: its middle and radius, in world units.
struct Gear {
    pxPoint at;
    double radius = 0.0;
};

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
enum class Action { Delete, Copy, Paste, Template, Explode, New, Save, Load, Build, RevealAll, Place, SaveChip };
// The toolbar's buttons: every action before Place.
inline constexpr int kActionCount = 10;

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
    entt::entity chip = entt::null;
    bool overwrite = false;
    std::optional<pxRect> bounds;
    const CatalogEntry* example = nullptr;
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
    // In columns of kHotbarRows.
    static constexpr int kHotbarCount = 20;
    static constexpr int kHotbarRows = 11;
    static constexpr std::array<PieceKind, kHotbarCount> kHotbar = {
        PieceKind::Power,  PieceKind::Lamp,   PieceKind::And,    PieceKind::Or,      PieceKind::Not,      PieceKind::Xor,
        PieceKind::Nand,   PieceKind::Nor,    PieceKind::Xnor,   PieceKind::Buf,     PieceKind::Relay,
        PieceKind::In,     PieceKind::Out,    PieceKind::Pack,   PieceKind::Unpack,  PieceKind::Clock,    PieceKind::Button,
        PieceKind::Display, PieceKind::Display8, PieceKind::Probe};
    // The hotbar's slots together, in view pixels.
    static pxRect HotbarRect();
    // A hotbar slot, in view pixels.
    static pxRect SlotRect(int index);
    // A toolbar button, in view pixels, along the top beside the hotbar.
    static pxRect ButtonRect(Action action, double viewWidth = 1280);
    static pxRect CatalogButton(pxVec2 view);
    static pxRect WelcomeButton(pxVec2 view, bool example);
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
    static constexpr double kGrid = kCircuitGrid;

    // Forgets what pointed into the World, which is being built again.
    void Reset();
    void AfterHistory(pixie::World& world);
    std::function<void(pixie::World&)> beforeEdit;
    void Checkpoint(pixie::World& world) { if (beforeEdit) beforeEdit(world); }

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
    bool UsesEscape() const {
        return IsNaming() || Viewing() || HasTool() || IsWiring() || menuOpen_ || catalog_.IsOpen() || pieceMenu_.IsOpen() ||
            buildingChip_ || chipSaveChoice_ || dragging_ || boxing_ || !nodeWires_.empty() || !selection_.empty();
    }
    PieceMenu& GetPieceMenu() { return pieceMenu_; }
    CatalogBrowser& Catalog() { return catalog_; }
    const CatalogEntry* CatalogTool() const { return catalogTool_; }
    const CatalogEntry* Lesson() const { return lesson_; }
    bool cpuRunning = false;
    void SetLesson(const CatalogEntry* entry) { lesson_ = entry; showLesson_ = true; lastSave_.clear(); }
    bool ShowingLesson() const { return lesson_ && showLesson_ && !Viewing() && !menuOpen_; }
    void OpenCatalog(CatalogPage page);
    void ChooseCatalogEntry(pixie::World& world, const CatalogEntry& entry);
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
    const std::vector<SaveInfo>& Saves() const { return loadBrowser_.Saves(); }
    void SetSaves(std::vector<SaveInfo> saves) {
        // Transfer the temporary list into the browser; do not copy all names and paths again.
        loadBrowser_.SetSaves(std::move(saves));
    }
    LoadBrowser& GetLoadBrowser() { return loadBrowser_; }
    bool TakeSavesWanted();
    // Whether the open menu is the Load menu's saves rather than the templates.
    bool IsLoadMenuOpen() const { return menuOpen_ && loadMenu_; }
    // Visible rows only. Legacy shelf names templates/bundles alias the Chips/Packages groups.
    std::optional<pxRect> SaveRowRect(std::size_t index) const;
    std::optional<pxRect> ShelfRowRect(std::string_view shelf) const;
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

    // The numbers' panel and the signal's speed (see Panel).
    Panel& GetPanel() { return panel_; }

    // A chip's gear reveals its content inside its box, at the box's scale, and hides it again; the
    // chips there have their gears too. A double click on a chip goes into the inside view
    // (ViewChip): its content at full size and nothing else, read-only, where the chips have their
    // gears and double clicks too. A trail over the circuit names the chips entered, from the circuit
    // itself, and a click on one, or Esc for one level, goes back out to the view it was entered from.
    bool Viewing() const { return !path_.empty(); }
    bool BuildingChip() const { return buildingChip_; }
    static pxRect ChipSaveButtonRect(int index, pxVec2 view);
    static std::optional<Gear> LockOf(pixie::Entity chip, const pixie::Camera2D& camera);
    // The chips entered, outermost first.
    const std::vector<entt::entity>& ViewPath() const { return path_; }
    // Into `chip`'s inside view, through the chips around it, from the one on view.
    void Enter(pixie::World& world, const pixie::Camera2D& camera, pixie::Entity chip);
    // Back out to `depth` chips deep: 0 is the circuit itself.
    void Leave(pixie::World& world, std::size_t depth);
    // Where the camera is to look now, after going in or out of a chip, once.
    std::optional<Framing> TakeFraming();
    // A piece turned (R) or mirrored (F) inside a chip, in the inside view, where a click selects a
    // chip: it turns in every chip of the same name (TurnInside), and the project turns it in the
    // template (TurnInTemplate). Those turned since the last call, once.
    struct Turned {
        pixie::Entity piece;
        bool turn = true;
    };
    std::vector<Turned> TakeTurned();
    // The gear of `chip` drawn through `camera`, once its box is tall enough on screen to hold one.
    static std::optional<Gear> GearOf(pixie::Entity chip, const pixie::Camera2D& camera);
    // The chip on view whose gear lies under `cursor`, the innermost.
    static pixie::Entity GearAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The chip on view whose box lies under `cursor`, the innermost.
    static pixie::Entity ChipAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // A piece inside a chip, shown, that a person operates (a pinpad, a keypad, a button, a switch, a
    // clock) under `cursor`: on a device's face, or in a chip revealed or viewed. Operating it is no
    // edit: it works even in a read-only chip.
    static pixie::Entity OperableAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The handle that resizes the one chip selected at the top: a square at the corner of its box at
    // the bottom right of the screen, kHandlePixels wide; its middle, in world units.
    static std::optional<pxPoint> ResizeHandle(pixie::Entity chip, const pixie::Camera2D& camera);
    static std::vector<pxPoint> ResizeHandles(pixie::Entity chip, const pixie::Camera2D& camera);
    static constexpr double kHandlePixels = 10.0;
    // Two clicks on the same chip within this many seconds are a double click.
    static constexpr double kDoubleClick = 0.4;
    // A gear's radius on screen, at most, in view pixels.
    static constexpr double kGearPixels = 9.0;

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
    // Read-only hover follows visible rounded paths, including revealed and inspected chip contents.
    static pixie::Entity HoverWireAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);

    // The junctions where the wires on view meet (FindJunctions): those at the top, or right inside
    // the chip viewed. Found again only when one of those wires has changed.
    const std::vector<Junction>& Junctions(pixie::World& world);
    // The junction within kJunctionReach view pixels of `cursor`, the nearest.
    std::optional<Junction> JunctionAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // A junction is drawn kJunctionPixels view pixels across at every zoom, and hovered within
    // kJunctionReach of its middle.
    static constexpr double kJunctionPixels = 5.0;
    static constexpr double kJunctionReach = 6.0;
    // The color a hovered junction draws its wire `index` in: cyan, magenta, then others.
    static pxColorRgba JunctionColor(std::size_t index);
    // What a wire joins, as a hovered junction says: "AND #3 -> OR #1, input 2".
    static std::string DescribeWire(pixie::World& world, pixie::Entity wire);
    static pxPoint Snap(pxPoint world);

private:
    void ChooseTool(PieceKind kind);
    void ChooseTemplate(std::size_t index);
    // Puts the chosen piece or template down.
    void DropTool();
    bool HasTool() const { return tool_ || templateTool_ || catalogTool_; }
    bool ShowWelcome(pixie::World& world, pxVec2 view) const;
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
    // The authored bend of an editable wire within kPinReach view pixels of `cursor`, the nearest.
    std::optional<BendRef> BendAt(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor) const;
    void BeginNodeDrag(std::span<const pixie::Entity> wires, pxPoint at);
    // The valid input nearest the cursor within kSnapReach, while wiring.
    std::optional<PinRef> SnapTarget(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor);
    // The route the wire being drawn would take to `target`, or to the cursor.
    std::vector<pxPoint> Preview(pixie::World& world, const pixie::Camera2D& camera, const std::optional<PinRef>& target) const;
    // Whether a wire being drawn may end at `input`.
    bool Accepts(pixie::World& world, const PinRef& input);

    Panel panel_;
    std::optional<PieceKind> tool_;
    Page page_ = Page::Pieces;
    std::vector<TemplateInfo> templates_;
    bool templatesWanted_ = false;
    std::optional<std::size_t> templateTool_;
    CatalogBrowser catalog_;
    const CatalogEntry* catalogTool_ = nullptr;
    const CatalogEntry* lesson_ = nullptr;
    bool showLesson_ = true;
    bool menuOpen_ = false;
    // The open menu lists the saves (Load), not the templates.
    bool loadMenu_ = false;
    LoadBrowser loadBrowser_;
    PieceMenu pieceMenu_;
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
    // Internal wire bends at the start of a group drag, before any grid snapping.
    struct DragWire {
        pixie::Entity entity;
        std::vector<pxPoint> bends;
        unsigned ends = 3;
    };
    std::vector<DragWire> pressWires_;
    std::vector<DragWire> nodeWires_;
    std::vector<BendRef> nodeBends_;
    pxPoint nodeAt_;
    bool dragging_ = false;
    bool buildingChip_ = false;
    bool namingChip_ = false;
    bool chipSaveChoice_ = false;
    bool resizingEditor_ = false;
    unsigned editorResizeEdges_ = 0;
    pxRect editorResizeBounds_;
    pxPoint editorResizeStart_;
    pixie::Entity savingChip_;
    pixie::Entity movingWallPort_;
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
    // The junctions on view, the wires they were found from (by a key of their places), and the one
    // under the cursor at the last drawing.
    std::vector<Junction> junctions_;
    std::uint64_t junctionsKey_ = 0;
    bool junctionsKnown_ = false;
    std::optional<Junction> hoveredJunction_;
    double messageUntil_ = 0.0;
    // The inside view: the chips entered, the view each was entered from, where the camera is to go,
    // and the trail's clickable names as last drawn, by depth.
    std::vector<entt::entity> path_;
    std::vector<Framing> cameras_;
    std::optional<Framing> framing_;
    std::vector<pxRect> crumbs_;
    std::vector<Turned> turned_;
    // A chip being resized by its handle: its transform and box's half size when the drag began, and
    // its handle's corner in its own space (the opposite one stays put).
    pixie::Entity resizing_;
    pixie::Transform2D resizeFrom_;
    pxVec2 resizeHalf_;
    pxPoint resizeCorner_;
    unsigned resizeAxes_ = 3;
    void Resize(pixie::World& world, const pixie::Camera2D& camera, pxPoint cursor, bool keepAspect);
    // The chip last clicked, and when, for a double click.
    pixie::Entity clickedChip_;
    double clickedAt_ = 0.0;
};
