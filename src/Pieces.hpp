#pragma once

#include "pixie/runtime/Entity.hpp"

#include <pixie/math/pxVec.hpp>
#include <pixie/pxColorRgba.hpp>
#include <pixie/pxPoint.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pixie {
class ComponentTypes;
struct Transform2D;
}

// What a piece is. The gates come first, in the order of their truth tables below; kinds are only
// ever added at the end, since scenes save them by name and the editor lists them in this order.
enum class PieceKind {
    And,
    Or,
    Not,
    Xor,
    Nand,
    Nor,
    Xnor,
    Buf,
    Power,
    Lamp,
    Relay,
    // A port: one input and one output, labelled. Its output is its input when it is wired, else its
    // switch; inside a chip it is one of the chip's inputs.
    In,
    // A port: its output follows its input, and it lights when high; inside a chip it is one of the
    // chip's outputs.
    Out,
    // One output that flips every `period` seconds while it runs.
    Clock,
    // A placed template: a box whose pins are the ports of the circuit inside it (see Chips.hpp).
    Chip,
    // Ten keys, 0 to 9, and ten outputs, one per key: the pressed key's output is 1, the others 0
    // (one-hot). A click on a key presses it; a click on the pressed key lets it go.
    Keypad,
    // A seven-segment display: seven inputs, a to g, each lighting its segment.
    Display,
    // Two crossing channels on a circle, for wires that must cross: left in, right out (red), and top
    // in, bottom out (blue); each output follows its own input a step later.
    Splitter,
    // A push button: its output is 1 while it is held down, and after it is let go until it has lasted
    // kButtonHold seconds and the circuit has settled (kPressWait at most), so a quick click still makes
    // a pulse long enough for the deepest circuit to take.
    Button,
    // A logic analyzer: 1 to kProbeMostInputs inputs, and the last kProbeSteps steps of each drawn as a
    // waveform across its box, the newest on the right.
    Probe,
    // A pinpad: keys 0 to 9, C, and OK, and outputs D0..D9, K, CLR, and OK. A press of a digit raises
    // its D, then K, then lowers K, then its D; OK raises OK, lowers it, then pulses CLR; C pulses CLR.
    // Each step waits until nothing is left to happen in the circuit (or kPressWait), so a circuit
    // reading it takes the digit on K's rise whatever its depth. Presses wait their turn.
    Pinpad,
    // A numeric display: seven-segment digits side by side, 1 to 12 (8 at first; + and - add and take
    // one): 7 inputs each, a to g of digit 0 (the rightmost) first, then digit 1, and so on to the
    // leftmost. The kind is the generic numericDisplay<N>; each one placed is a concrete one, named
    // with its digits ("numeric display 9").
    Display8,
    // A bus's two ends. A pack takes N bits (1 to 64, `inputs`) on N inputs and puts them on one bus
    // output; an unpack takes a bus of N on one input and puts its bits on N outputs. A bus wire runs
    // from a pack's output to an unpack's input of the same N, drawn thick and marked /N, and carries
    // the N bits as one change; an output feeds any number of them.
    Pack,
    Unpack,
};

inline constexpr int kPieceKindCount = 24;

// A piece of a circuit, on an entity with a Transform2D, and a Sprite (a Shape for a relay) when the
// engine draws it; ports, clocks, and chips are drawn by the game. Saved with the scene.
struct Piece {
    PieceKind kind = PieceKind::And;
    // How many input pins a gate has, 1 to 4; NOT, BUF, the lamp, the relay, and the ports have one,
    // the power source and the clock none, a chip one per input port inside it.
    int inputs = 2;
    // A power source's or an In port's switch; whether a clock runs.
    bool on = true;
    // A name shown beside it; a chip's pins take their ports' labels.
    std::string label;
    // A clock's half period: how long its output stays at 0 or at 1, in seconds.
    double period = 0.5;
    // A chip's outputs, one per output port inside it.
    int outputs = 1;
    // A keypad's pressed key, 0 to 9; -1 for none.
    int value = -1;
    // A chip's box width, made to follow its content's shape; 0 for the usual, 2 * kChipHalfWidth.
    double width = 0.0;
    // A device's box height, made to hold its face; 0 for its pins' height alone.
    double height = 0.0;
    // Optional normalized positions on the box perimeter; absent entries use the standard rows.
    std::vector<pxPoint> inputPositions;
    std::vector<pxPoint> outputPositions;
    int portOrder = -1;
};

// What a piece does while the game runs; not saved. Its outputs (a lamp's one value is whether it is
// lit); a clock's level and time since it last flipped, or a button's level and time since it was
// pressed, and whether the mouse holds it; a probe's last steps, a bit per input, the oldest first.
struct PieceState {
    std::vector<bool> outputs;
    // An input changed in an earlier step: the piece evaluates in the next.
    bool dirty = true;
    bool level = false;
    double elapsed = 0.0;
    bool held = false;
    std::deque<std::uint8_t> trace;
    // A pinpad's presses waiting their turn, the one being sent (-1: none), and its step (0: none).
    std::deque<int> presses;
    int key = -1;
    int phase = 0;
};

// How long a button's pulse lasts at least, in seconds; how many inputs a probe takes at most, and
// how many steps it shows.
inline constexpr double kButtonHold = 0.1;
// How long a press (a button's pulse, a pinpad's step) waits at most for the circuit to settle, in
// seconds of the circuit's time: a circuit that never settles (a clock running) still gets it.
inline constexpr double kPressWait = 60.0;
inline constexpr int kProbeMostInputs = 8;
inline constexpr std::size_t kProbeSteps = 240;
// Presses a button (`down`), or lets it go: held, it is 1; let go, it falls once kButtonHold is up and
// the circuit has settled, or kPressWait is up.
void HoldButton(pixie::Entity button, bool down);

// A pinpad's keys: the digits 0 to 9, OK (kPinpadOk), and C (kPinpadClear); its outputs: D0..D9,
// then K, CLR, and OK; and the longest it waits for the circuit at a step, in seconds of the circuit's
// time.
inline constexpr int kPinpadOk = 10;
inline constexpr int kPinpadClear = 11;
inline constexpr int kPinpadK = 10;
inline constexpr int kPinpadClr = 11;
inline constexpr int kPinpadOkOut = 12;
// How much bigger than its pins need a pinpad is drawn, keys and box, so it is easy to find and press.
inline constexpr double kPinpadScale = 2.0;
// A pinpad's key `key` in its own space; the key under `local`, if any; and what its outputs are at a
// press's step (`key`, `phase`; phase 0: all low).
struct KeyRect;
KeyRect PinpadKey(int key);
std::optional<int> PinpadKeyAt(pxPoint local);
std::vector<bool> PinpadOutputs(int key, int phase);
// How many steps a press of `key` has.
int PinpadSteps(int key);
// Queues a press of `key` on a pinpad. Returns false when the queue is full.
bool PressPinpad(pixie::Entity pinpad, int key);

// A numeric display's digits, and digit `digit`'s cell (0 the rightmost): its middle in the display's
// own space; its segments are DisplaySegment's, twice as large, around it.
int DisplayDigits(const Piece& piece);
pxPoint Display8Digit(int digit, int digits);
inline constexpr double kDisplay8Scale = 2.0;
inline constexpr int kMostDigits = 12;

// Whether a piece is one of a chip's inputs (a power source or an In port) or outputs (a lamp or an
// Out port) when it lies inside one; and whether the game draws it as a box (ports, clocks, chips).
bool IsInputPort(PieceKind kind);
bool IsOutputPort(PieceKind kind);
bool IsBox(PieceKind kind);
// Whether a piece only routes wires (a splitter, a relay, a bus's pack or unpack): hidden with them.
bool RoutesOnly(PieceKind kind);

// The names the editor shows for PieceKind, in its order.
std::vector<std::string> PieceKindNames();
// "AND", "power source", ...: what the hotbar calls a piece.
std::string_view DisplayName(PieceKind kind);
bool IsGate(PieceKind kind);

// The inputs a piece of `kind` has when it asks for `requested`: 1 to 4 for the gates with several,
// 1 for NOT, BUF, the lamp, the relay, and the ports, 0 for a power source and a clock, as many as
// asked for a chip.
int InputCount(PieceKind kind, int requested);
// How many output pins a piece has: none for a lamp, a chip's `outputs`, else one. For a pack, its
// bits (its one pin carries them all); for an unpack, its outputs.
int OutputCount(const Piece& piece);

// The pins a piece draws and wires: a pack's N inputs and one output, an unpack's one input and N
// outputs; for every other piece, InputCount and OutputCount.
int InputPins(const Piece& piece);
int OutputPins(const Piece& piece);
// The bits a pin carries, among the piece's inputs or outputs: the first and how many. A pack's output
// and an unpack's input carry all N; every other pin carries its own one.
struct Lanes {
    int first = 0;
    int count = 1;
};
Lanes InputLanes(const Piece& piece, int pin);
Lanes OutputLanes(const Piece& piece, int pin);
inline constexpr int kMostLanes = 64;

// A gate's output for its inputs; a lamp, a relay, and an Out port give their one input, a power
// source its switch. Missing inputs read 0. Ports that read their switch, clocks, and chips are
// evaluated by the signals' step.
bool Evaluate(const Piece& piece, const std::vector<bool>& inputs);

// The sprite's name in gates.json ("and", "power-on", "lamp-off"); empty for a relay, which is a
// Shape.
std::string SpriteName(const Piece& piece, bool lit);
// The image a piece shows in the world (the 256-pixel sprite), and in the hotbar at `size` pixels.
std::string WorldImage(const Piece& piece, bool lit);
std::string IconImage(PieceKind kind, int size);

// A pin as the game draws and wires it: where it meets the body, where its stub ends (wires start
// and end there), and which way it points, away from the body, as a unit vector.
struct Pin {
    pxPoint base;
    pxPoint end;
    pxVec2 out{1.0, 0.0};
};

// Where a piece's pins and body are in the World.
struct PieceGeometry {
    std::vector<Pin> inputs;
    std::vector<Pin> outputs;
    // Output pin `index`, if the piece has it.
    std::optional<Pin> Output(std::size_t index = 0) const {
        return index < outputs.size() ? std::optional<Pin>(outputs[index]) : std::nullopt;
    }
    // The body's corners, clockwise from its top-left before turning.
    std::array<pxPoint, 4> body{};
    pxPoint center;
};

// The geometry of a piece of `piece`'s kind and inputs at `transform`: the anchors of gates.json for
// sprites, turned and mirrored through SpritePoint; a relay's from its circle; a box's from its
// rectangle (BoxHalfSize), inputs on its left and outputs on its right, kPinPitch apart.
PieceGeometry GeometryOf(const Piece& piece, const pixie::Transform2D& transform);

// Whether `point` lies on the piece's body.
bool BodyContains(const Piece& piece, const pixie::Transform2D& transform, pxPoint point);

// A new piece at `at`, in the scene: a Transform2D, the Piece, and its look.
pixie::Entity CreatePiece(pixie::World& world, PieceKind kind, pxPoint at);
// Sets a piece's Sprite (or Shape) to show its kind and state.
void UpdateLook(pixie::Entity piece, bool lit);

// Describes Piece for tools and scenes.
void DescribePiece(pixie::ComponentTypes& types);

// Half the size of a box (a port, a clock, a chip, a keypad, or a display) before its transform's
// scale, in world units.
pxVec2 BoxHalfSize(const Piece& piece);
// A point of a box's (or a relay's or a splitter's) own space in the World: scaled (mirrored by a
// negative X), then turned and moved; and a World point back in that space.
pxPoint BoxPoint(const pixie::Transform2D& transform, pxPoint local);
pxPoint BoxLocal(const pixie::Transform2D& transform, pxPoint world);

// A keypad's key `digit` in its own space: center and half size. Keys sit 7 8 9 / 4 5 6 / 1 2 3 / 0.
struct KeyRect {
    pxPoint center;
    double half = 10.0;
};
KeyRect KeypadKey(int digit);
// The key under `local` (the keypad's own space), if any.
std::optional<int> KeypadKeyAt(pxPoint local);

// A display's segment `index` (a to g) in its own space: its two ends.
std::array<pxPoint, 2> DisplaySegment(int index);

// A splitter's radius, and the colors telling its two channels apart.
inline constexpr double kSplitterRadius = 12.0;
inline constexpr double kPinPitch = 24.0;
inline constexpr double kChipHalfWidth = 60.0;
// A chip's box is at most this many times as wide as it is tall, and at most kChipWidest wide.
inline constexpr double kChipMostWide = 8.0;
inline constexpr double kChipWidest = 8192.0;

// How large a piece is drawn: the 256-pixel sprites scaled to kPieceSize world units.
inline constexpr double kSpritePixels = 256.0;
inline constexpr double kPieceSize = 64.0;
// How far a pin's stub reaches out of the body, and a relay's radius, in world units.
inline constexpr double kStub = 10.0;
inline constexpr double kRelayRadius = 8.0;

// The colors of the game: a signal at 0 and at 1, and a piece's body.
inline constexpr pxColorRgba kLow{92, 104, 128};
inline constexpr pxColorRgba kHigh{255, 210, 74};
inline constexpr pxColorRgba kBody{222, 228, 240};
inline constexpr pxColorRgba kChannelColors[2] = {pxColorRgba(235, 90, 80), pxColorRgba(90, 140, 255)};
