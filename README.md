# LogicSandbox

Build a circuit, follow a signal and open any chip to see how it works. This digital logic
playground grew from a simple experiment on PixieEngine. Can you make a lamp light and explain
why it lights? Start with two switches, then combine the same gates into an adder, a memory,
a working calculator or a processor that runs a program.

**[Download for Windows x64](https://github.com/Sakamoto0110/LogicSandbox/releases/latest/download/LogicSandbox-Windows-x64.zip)** · **[Player guide](GUIDE.md)** · **[8-bit CPU and assembler](CPU8.md)** · **[Processor lab](PROCESSOR.md)** · **[137 component families](COMPONENTS.md)** · **[Handbook (PDF)](output/pdf/LogicSandbox-Handbook.pdf)**

Extract the whole ZIP and launch `LogicSandbox.exe`. The player requires a Windows x64 computer
with AVX2, FMA, F16C and OpenGL 4.5 core. All components and examples are included.

## Your first experiment

1. Choose **Start sandbox** to open a clean, paused bench at 1x. Press **C** for the catalog.
2. Select **Basic**, type `XOR` and choose **Try**. Flip the two switches. The lamp lights only when one switch is on.
3. Clear the search with **Delete**. Try the **Basic** half adder with both inputs on, then try the **Intermediate** 4-bit adder. Follow the carry.
4. Open **Advanced** and try the ALU. Toggle OP0 to change 5 + 2 into 5 - 2. Double-click the chip to inspect the gates inside.

![The ALU on a wired test bench in LogicSandbox](docs/handbook/alu.png)

| Catalog | What you can explore |
| --- | --- |
| Basic · 20 entries | Switches, gates, ports, a clock and one-bit storage |
| Intermediate · 55 entries | Selection, arithmetic, counters, buses, registers, ROM, RAM and SRAM |
| Advanced · 85 entries | Dual-port memory, queues, controllers, cache, functional units, 48 instruction components and two systems |
| Examples · 14 circuits | First light, memory experiments, displays, the modular calculator, two CPUs and a pipeline trainer |

The 160 catalog entries include extra widths, tools and supporting circuits for the 137 families.
Choose **Try** on any of the 137 chips or eight gates to start a wired experiment.
**C → Examples → Modular calculator** imports the 65,944-piece demonstration on demand.
The [guide](GUIDE.md) walks through saving, loading, writing two RAM addresses and operating the calculator.
The [364-page handbook](output/pdf/LogicSandbox-Handbook.pdf) links each build to a test and gives
the pin connections of 136 reusable chips, including the 8-bit processor and its internal parts.

## Make an instruction and run it

Choose **C → Examples → Program an 8-bit CPU**. Press **P**, choose **Blank** and paste this program.

```asm
.op TICK 1 ADD 1 OUT
LDI 41
TICK
HALT
```

Choose **Load ROM** and press **F5**. The CPU stops with **42** on A and OUT. Use **CLR** and
**F6** to replay one clock at a time. The first line defines TICK in control slot 1. Each use of
TICK occupies a single program word, adds one to A and publishes the result. Try changing 1 after
ADD to 10. A and OUT should now read 51.

![The editor shows the assembly source, the control ROM and the bits sent to the CPU.](docs/handbook/cpu8-editor.png)

The [8-bit lab](CPU8.md) combines fetch, decode and execute with forwarding, load stalls and four
interrupt inputs. Each 12-bit program word holds a four-bit opcode and an eight-bit operand.
Fifteen [programmable slots](CPU8.md#define-your-own-instruction) select existing circuits and a
constant. Open the processor to study the gates behind each operation. For a guided interrupt,
load **Interrupts**, keep IE high and raise IRQ0 only for clock 4. [Follow the handler](CPU8.md#service-an-interrupt)
until OUT reads 99, then see the interrupted program resume and reach 243.

The player includes the circuit, the editor and four programs. Start with [a sum](programs/first-sum.asm),
then try [custom instructions](programs/custom.asm), [a loop](programs/countdown.asm) and
[an interrupt handler](programs/interrupts.asm). You can also
[download just the circuit](https://github.com/Sakamoto0110/LogicSandbox/releases/latest/download/LogicSandbox-CPU8.json)
and [import it as a portable save](GUIDE.md#program-an-8-bit-cpu). The handbook walks through
the 8-bit lab on pages 29–36. Page 32 explains how to define instructions.

## Run a program on a circuit

Choose **C → Examples → Run a 4-bit CPU**. Leave EXT low. Let the signals settle between presses
of **CLK**. After four pulses, PC is 4 and A holds 6. The next instruction, **JNZ -2**, takes
the processor back to address 3. After 17 pulses, the program reaches HALT at address 9.
The accumulator shows the four low bits of 9 + 9.

![The circuit after 17 pulses. HALT is high and A holds 2.](docs/handbook/cpu-end.png)

The [processor lab](PROCESSOR.md) explains [all 16 opcodes](PROCESSOR.md#read-the-instruction-set),
[every clock edge](PROCESSOR.md#trace-all-17-clock-pulses) and [how to enter your own bytes](PROCESSOR.md#enter-a-program-by-hand).
Open **Examples → Pause a pipeline** to see two stages hold, drain and redirect.
This second model isolates instruction movement. Arithmetic and memory writes run in the CPU example.

| Advanced topic | Parts | First question to investigate |
| --- | ---: | --- |
| Fetch | 8 | [What happens when the buffer fills?](PROCESSOR.md#isolate-fetch-and-decode) |
| Decode | 8 | [Which bits select a register and an operation?](PROCESSOR.md#read-the-instruction-set) |
| Control | 8 | [What makes a microprogram branch?](PROCESSOR.md#compare-two-control-strategies) |
| Flow | 11 | [How does a masked request survive?](PROCESSOR.md#keep-a-request-until-service) |
| Pipeline | 13 | [Why can a finished instruction still be waiting?](PROCESSOR.md#retire-in-program-order) |

The 4-bit CPU uses one return link and a 16-byte ROM. The **Systems** filter places either complete
system as a reusable chip. Microcode, interrupt handling, prediction and out-of-order execution
have independent benches where each signal can be controlled directly.

## Play

**Enter** starts the sandbox. **Explore examples** opens the example browser. Esc opens
**Resume / Quit** when no tool, dialog, selection or chip view already uses it. Resume restores
the previous pause state.

| Input | Effect |
|---|---|
| C | Browse components and examples. Enter places a part, Shift+Enter tries it on a wired bench. |
| H | Show or hide the exercise panel. |
| 1 to 9, or a click on the bar | Chooses a piece: power source, lamp, AND, OR, NOT, XOR, NAND, NOR, XNOR; BUF, the relay, the In and Out ports, a bus's pack and unpack, the clock, the button, the 7-segment and numeric displays, and the probe from the bar (two columns). The catalog also offers the keypad, pinpad and isolated crossing. |
| Left click on empty space | Places the chosen piece there, on a grid of 16 units; places another on the next click |
| Esc, right click | Puts the chosen piece down (or cancels a wire) |
| Right click on a ring with a wire | Removes that wire, when no wire is being drawn and no piece is chosen |
| Click a dot (an output), then a ring (an input) | A wire between them; clicks on empty space between add bends it passes through |
| Click on a piece or a wire | Selects it; Shift adds or removes it from the selection |
| Hover a wire | Highlights its whole visible route in cyan, including rounded corners; junctions keep their separate wire colors |
| Hover a bus or its pack/unpack | Highlights the bus fanout, individual bit leads, and visible endpoints |
| Click on a wire node | Selects that node; the selected wire shows its authored bends and automatic corners |
| Drag a wire node or junction | Moves that node on the grid; a junction moves all its participating routes together, preserving their electrical endpoints; Esc/right click cancels the drag |
| Drag a piece | Moves internal bends with the selection; the nearest bend of each external lead follows its moved endpoint while farther bends stay anchored |
| Drag a selected chip's side or corner handle | Changes width/height independently; Shift preserves aspect ratio. Device faces stretch with the box. |
| Ctrl + Z / Ctrl + U | Undo / redo authored edits; Ctrl + Y and Ctrl + Shift + Z also redo. Signal time and save-file writes are not rewound. |
| Open all / Close all | Reveals / hides every nested chip; locks and electrical endpoints are unchanged |
| E inside a chip | Unlocks / locks this instance for editing |
| Zoom in at the limit, over a chip | Focuses its full-size inside view; Esc returns |
| Drag on empty space | A box: selects the pieces whose centers are in it and the wires between them; Shift adds to the selection |
| Click a power source, or an In port with no wire into it | Switches it on or off |
| Click a clock | Starts or stops it |
| Hold a button | Its output is 1 while it is held, and after a quick click for at least 0.1 s and until the circuit settles |
| Click a pinpad's key | Presses it: the presses are sent one after the other, each in its steps |
| Space | Pauses the signals, or runs them again (the panel's Pause / Run) |
| F3 / F3+C | Engine rates/CPU telemetry / native command bar; `-telemetry true` or `-telemetry false` controls collection |
| F4 | Shows or hides circuit detail: chip depth, pending signals and timings; hiding it does not stop collection |
| . (while paused) | Runs one step (the panel's Step) |
| R / F | Turns the selection a quarter / mirrors it |
| Build chip | Draws the chip boundary around a circuit, then opens its editor; becomes Finish chip while editing |
| + / - | More or fewer inputs on selected gates/probes; more or fewer bus bits (1 to 16); double or halve a selected clock's complete pulses/sec (0.0625 to 30). Numeric displays change by one digit. Wires on removed pins go; changing bus width disconnects its bus wire. |
| Right click an already placed BUS or CLK | Opens its settings. Type a width or complete pulses per simulation second; Apply/Enter commits, Cancel/Esc or clicking outside discards the draft. A right click while wiring still cancels the wire. |
| L | Types the label of the one selected piece (as a template's name); Enter sets it |
| X | Takes the selected chips apart into loose pieces |
| Click a chip's gear | Reveals its circuit inside its box, or hides it again (see below); a device's in place of its face |
| Click a key, a button, or a switch inside a locked chip | Operates it without editing, on its face or in its inspected circuit |
| Double click a chip | Opens its circuit at full size; locked chips are read-only, unlocked chips are editable |
| Esc, or a click on the trail (inside a chip) | Goes back out a level, or to the chip or circuit clicked, as the view was |
| Unlock a selected chip with its lock | Edits only this instance; R/F turns or mirrors its selected pieces |
| Del | Removes the selected bend, and the wire routes again through the others; without one, the selected wires and pieces, with the pieces' wires |
| Middle drag, wheel | Pans, and zooms around the cursor |
| Ctrl + C | Copies the selected pieces and the wires between them |
| Ctrl + V | Pastes the copy around the cursor, with new pieces, selected |
| Tab | Switches the hotbar between the pieces and the templates |
| 1 to 9, 0 (Templates page) | Chooses one of the first nine templates, or opens the menu of all; a click on a slot or a row does the same |
| Left click with a template chosen | Places it as a chip at the mouse, new and selected; places another on the next click |
| T | Makes the selected pieces a template: type its name (letters, digits, spaces, -), Enter saves, Esc gives up |
| Home / End (physical circuit board) | Frames the revealed circuit / its real controls and displays; hidden contents stay hidden |
| Ctrl + N | A new, empty circuit; the one on screen goes, unsaved |
| Ctrl + S | Saves the selection, or with nothing selected the whole circuit, under a name you type (the last one given comes back); see [Saves](#saves) |
| Ctrl + O | Opens Load: Circuits, Devices, Chips, and a separate Portable packages group. Click a header to expand/collapse; scroll with the wheel, scrollbar, PgUp/PgDn, Home/End. Open replaces the current circuit; Insert contents adds the saved contents at the middle of the view, selected and at rest. Esc or a click outside closes the browser. |

A wire starts only at an output and ends only at an input; an output feeds any number of wires,
an input takes one. A gate cannot feed itself. A wire may cross other wires, or run along them: where
two wires from different outputs meet, a **junction** marks it, a small dot of the same size at every
zoom, one where they cross and one at each end of a stretch they share; wires from the same output,
which meet at its pin, make none. A junction only shows where wires meet: it joins nothing, and each
wire keeps its own signal. With the cursor on one, each of its wires is drawn whole in a color of its
own (cyan, magenta, then others), and a tooltip says what each joins ("AND #3 -> OR #1, input 2",
a piece by its label when it has one). While wiring, the inputs a wire may end at are lit, the others
dimmed, and the wire snaps to a lit input near the cursor. The game says why when it refuses.

A change of an output takes 0.1 s down any wire, short or long, inside a chip or not, drawn as the
wire's color changing from its start; a piece evaluates one step after a change reaches it, so a
loop oscillates at a pace you can watch. A circuit's timing is in how many wires and gates a signal
passes, not in how it is drawn: moving a piece or widening a chip changes no race. A wire carries
its changes in order, none overtaking another: a pulse shorter than the wire travels down it whole,
drawn as a lit stretch, and arrives.

Pieces that have not run yet (loaded, pasted, placed from a template) start at rest: at the first
step they settle at once, as if every wire were instant, each in turn, a change followed through
before a piece it raced with. So a loaded circuit starts with its wires lit where high, and a latch
starts holding one state or the other, as a real one powers up, instead of its two gates flipping
together forever; a ring that never settles runs on.

When a lamp lights, the game says so, and the sandbox goes on.

The toolbar along the top, beside the hotbar, has Delete, Copy, Paste, Template, Explode, New, Save,
Load, and Build chip. The first eight do what Del, Ctrl + C, Ctrl + V, T, X, Ctrl + N, Ctrl + S, and Ctrl + O do, except
that the Paste button pastes 32 units aside from the copy, further at each paste. A button with
nothing to act on is dimmed, and a hovered one names its key. The copy stays in the game, not in the
system's clipboard.

An **In port** has an input and an output: its output is its input when a wire comes into it, else
its switch. An **Out port** passes its input on and lights when high. A **clock** flips its output
every half period while it runs. A **button** is 1 while the mouse holds it, and after it is let go
for at least 0.1 s and until nothing is left to happen in the circuit (60 s of the circuit's time at
most), so a quick click is still a pulse long enough for the deepest circuit to take. A **probe** (1 to 8 inputs, 4 at first) is a
logic analyzer: it draws the last 240 steps of each input as a waveform across its box, along its
input's row, the newest at the right, high above the row and low below.

A **pinpad** (drawn twice its pins' size, to find and press it easily) has keys 0 to 9, C, and OK,
and outputs D0..D9, K, CLR, and OK. A digit's press raises
its D, then K as well, then lowers K, then its D; OK raises OK, lowers it, then pulses CLR; C pulses
CLR. Each step waits until nothing is left to happen in the circuit (no piece to evaluate, no change
on a wire), or 60 s of the circuit's time, so a circuit takes the digit on K's rise however deep
it is, at any speed; only a circuit that never settles (a clock running) waits the 60 s. Presses
wait their turn, and a step never starts while a button is up or in the step it falls: one change at
a time from what waits for the circuit, even inside a sealed chip, which settles a button's rise at
once, well within its pulse. A **numeric display** shows 1 to 12 digits (8 at first;
+ / - adds or takes one), on seven inputs each: a to g of digit 0 (the rightmost) first, then digit
1, and so on to the leftmost. The kind is generic, numericDisplay<N>; each one placed is a concrete
one, named with its digits: "numeric display 9" (+ / - says which it became). The bar marks it NUM.

A **bus** carries many bits on one wire. A **pack** takes N bits (1 to 64, 8 at first, + / -) on N
inputs and puts them on its one output; an **unpack** takes them on its one input and puts them on N
outputs. A bus wire runs from a pack to an unpack of the same N, drawn thick and marked /N in the
middle of its longest run, and carries the N bits as one change; one pack feeds any number of buses,
which is how a set of bits reaches two places without its wires crossing. A bus cannot go into a pin
of one bit, nor a wire into a bus's pin. The save "bus demo": eight switches into a pack, its bus to
two unpacks, each one's bits on eight lights.

Any piece can carry a label (L), drawn inside a port's box and under anything else once it is large
enough on screen to read.

A template is a part of a circuit kept under a name, in `templates-v2/<name>.json` in the game's folder
of player files; one of the same name is replaced. Its pins are its power sources and In ports
(inputs) and its lamps and Out ports (outputs). Its meta holds the name, its inputs and outputs, and
its pieces and wires. The hotbar's Templates page lists them by name: each slot shows the start of
its name, and hovering shows its full name and inputs > outputs; the tenth slot, "...", opens a
menu of them all. The name is typed from the keys as on a US layout, without accents: the engine's
input has no typed text yet. The page also offers reusable library chips directly, resolving their
dependencies before placing them. The starter adders use the same two library files in Load and
this page; initialization does not write expanded template copies. A separately authored template
of the same name takes precedence on this page.

A placed template is a **chip**: a box with its name, its inputs on the left and its outputs on the
right, top to bottom as its ports lie, labelled by their labels; as tall as its pins need, and as
wide as its circuit's shape asks, up to eight times its height and 8192 units, so a chip with many
pins is no tower with its circuit a thin strip inside: the circuit fills the box. A chip is
**sealed**: it shows only its box, its name, and its pins' labels, at any zoom, and its circuit is
not stepped wire by wire. When a signal reaches one of its pins, its circuit runs at once, wave by
wave, a wave a gate: in each wave the gates reached evaluate from what came before it, and their
changes reach the gates they feed in the next. Inside a sealed chip a wire takes no time, a piece
does: what only routes signals (relays, splitters, buses' packs and unpacks, ports, and the pins of
chips inside it) passes a change on within the same wave, so routing costs nothing and no glitch
storms through it. Each change of its outputs then comes out when it would have, kWireTime a wave,
in order; the circuit around the chip still runs wire by wire. So a chip does what its circuit does,
latches and flip-flops holding, but only the wires outside chips cost each step. Its name fits
inside the top of its box, smaller where the box is narrow on screen, down to 8 pixels, and cut
short below that.

Click **Build chip**, then drag a box around the circuit and its In/Out ports. Connections to the
outside are preserved when they pass through those boundary ports. A wire crossing the box through
a gate or another non-port piece is rejected before the circuit changes.

The new chip opens unlocked in its own editing view. Drag a port's body to any of the four walls;
its external pin and internal wires follow it. Place, connect, move, label, rotate, copy, paste, and
delete pieces with the usual controls. Drag any free edge to move that wall independently, or a
corner to resize two walls together. The opposite walls and the internal circuit stay fixed.
Nested chips can be
resized in their parent's editor and unlocked to edit their own contents, one instance at a time.

**Save** or **Finish chip** offers **Overwrite**, **Create new**, and **Cancel**. Overwrite is enabled
when this instance has an existing portable file; Create new asks for a name and refuses a filename
already in use. A successful save locks the chip and returns to its parent view. Esc or the trail
can leave an editor without discarding the live edits; select the chip and use its lock to resume.

A selected chip has a **lock** beside its gear. Unlocking opens its editor; editing does not change
other instances or update their source files. The **gear** reveals or hides its circuit inside the
box. A **double click** opens a full-size inspection view: locked contents are read-only, and the
trail or Esc goes back out. These views keep the outside circuit running. The chips inside have
their own gears and locks. A locked view no longer propagates R/F edits into other instances.

New authoring saves are single portable packages in `saves-v2/bundles/`. They retain the full logic
and all nested definitions. Complete normalized definitions are shared within that file while each
placed instance gets its own live state. Their custom wall-pin positions and box dimensions survive
saving and loading. Load and the Templates page can place these packages directly. See
[chip authoring](docs/chip-authoring-2026-10-20.md) for the file and editing contracts.

The progression calculator uses a **physical circuit board**: its pinpad, AC, SUB, compute button,
displays, chips, and wires occupy one coordinate space. Its controls are the actual simulated
entities; each visible wire terminates at the component's real pin. Initially only the controls
and displays show. The gear reveals the backend and expands the boundary; another click hides it.
Controls stay at their actual circuit positions during both operations. Home frames the revealed
pipeline and End returns to the controls. Hidden contents remain hidden when zooming or framing. The simulator toolbar retains
speed, pause, step, and wire visibility; numeric A/B forwarding controls are disabled in normal play.
See [physical circuit boards](docs/circuit-board-2026-10-21.md) for persistence and validation.
**Pieces, devices, and chips.** A piece is a gate, a wire, or what only routes signals (a splitter, a
relay, a bus's pack and unpack). A device is what a person operates or reads, each with the inputs
and outputs it needs: a button has one output, which follows the click; a switch (a power source), a
keypad, a pinpad, a numeric display, a 7-segment display, a lamp, a clock, and a probe. A chip is a
component of a device: the encoder is one of the keypad's, the slots are the calculator's.

A template with interface pieces at its top (a pinpad, a keypad, a button, a 7-segment or numeric
display, or a probe) is itself a **device**. Placed, those pieces, and its power sources as its
switches, go on its **face**: upright at full size or larger, live, and operable, laid out by kind
(on top the keypads and pinpads, centered over the displays, each as wide as a third of the widest
display, and the buttons and switches in a column beside them, each label under it; under them the
displays in a column, right-justified on the widest, each label at its left). The displays come in
the order they lie in the circuit, top to bottom then left to right, as a circuit folded in rows
reads; the pads, buttons, and switches left to right. Its box is the face, with room for its pins'
labels; its In and Out ports, and its lamps, are its pins, and everything else stays sealed behind
the face. A display on the face is as tall as its digits rather than its pins, and no wire or pin
shows there. A click on a key, a button, or a switch there operates it, as at the top, and nothing
is selected. The gear of a device shows its circuit in its box in place of the face, its pieces back
in their places there and still operable, and back; a double click goes into its inside view.

The selected chip has eight square **handles** at its corners and side centers. Dragging a side
changes one dimension; corners change both. The opposite side/corner stays put. Shift preserves
the aspect ratio. A regular chip fits its contents again; a device stretches its face and pins
with its independent X/Y scales.
The size is saved with the circuit, and a loaded circuit gives its chips their saved sizes again.

A locked chip is read-only until unlocked: X takes it apart
into its loose pieces at full size, its outside wires on its ports (a source or a lamp that was a
pin becomes an In or Out port). Saving, copying, deleting, and making templates take a chip with
everything inside it.

**Devices**, the save "devices demo":

- the **keypad**: ten keys, 0 to 9, and ten outputs, one per key, one-hot: a click on a key presses
  it (its output is 1, the others 0), a click on the pressed key lets it go. The pressed key is
  saved.
- the **7-segment display**: seven inputs, a to g (top, upper right, lower right, bottom, lower left,
  upper left, middle), each lighting its segment.
- the **splitter**, a node where two wires cross on a piece of their own (no longer needed to cross
  them; it still keeps the two apart): a circle with two channels, left in and right
  out (marked red), top in and bottom out (marked blue), each output following its own input a step
  later; it turns and mirrors like any piece.

The demo lights one Out port per key of a keypad (5 pressed), shows 3 on a display from seven
switches, and crosses two sources' signals through a splitter into two lamps.

**From a key to a digit**, the save "keypad to display demo": a keypad (5 pressed) into the
"encoder 10 to 4", its four bits on four lights (B0 to B3) and on into the "bcd to 7 segment"
decoder, and the decoder into a display, which shows the key's digit. Each is a template of
templates, down to gates:

- "or 5": an OR4 and an OR2, an OR of five inputs.
- "encoder 10 to 4": D0 to D9 in, one-hot as the keypad gives them, the digit's bits out:
  B0 = D1 + D3 + D5 + D7 + D9 (an "or 5"), B1 = D2 + D3 + D6 + D7, B2 = D4 + D5 + D6 + D7,
  B3 = D8 + D9.
- "inverter 4": each bit out as it is and through a NOT (B0, nB0, B1, nB1, ...).
- "and plane": those eight in; B0 to B3, nB1, nB2 out as they came, then nine ANDs, P1 to P9, the
  products the segments need.
- "or plane": those fifteen in; each segment an OR of some of them (d an "or 5"), a to g out.
- "bcd to 7 segment": an "inverter 4", an "and plane", and an "or plane" in a row, each one's
  outputs straight into the next one's inputs.

Inside the encoder and the planes no two wires touch, and the circuit spreads along X: each input's
row runs right, a relay starts a column down for each input it feeds, and where a column crosses
another input's row it goes through a splitter, each signal on its own channel. The gates stand side
by side in a band under the rows, each just right of its columns, and each one's output runs down to
a row of its own and along it to an Out port at the right.

**Memory**, the save "memory demo": templates of templates, down to gates.

- "sr latch": R and S in, Q and nQ out; two NORs, each one's output into the other's input, the two
  loops crossing once through a splitter. S sets Q, R resets it, and with both at 0 it holds.
- "d latch": D and E in; while E is 1, Q follows D, and when E falls it holds. An "sr latch" with
  R = nD·E and S = D·E.
- "dff": D, CLK, and CLR in; Q takes D when CLK rises, and holds otherwise; CLR clears it. Two "d
  latch"es, the master open while CLK is 0 and the slave while it is 1, both open with D held at 0
  while CLR is 1; a plane makes their enables.
- "t flip-flop": T, CLK, and CLR in; Q turns over at each rising CLK while T is 1. A "dff" whose D is
  T xor Q.
- "register 4" and "register 8": D0.., CLK, and CLR in, Q0.. out; a "dff" per bit on one clock.
- "shift register 8": SI, CLK, and CLR in, Q0..Q7 out; at each rising CLK every bit takes the one
  before it, and Q0 takes SI. The clock runs along the row right to left, so a bit takes the one
  before it before that one changes.
- "counter 4": CLK and CLR in, Q0..Q3 out; counts CLK's rises, and wraps at 16. A ripple of "t
  flip-flop"s, each with T held at 1 by a NOT with nothing in it, each clocked by the one before it
  falling.

The demo has a dff with a switch on D and buttons on CLK and CLR, and a counter 4 with buttons on
CLK and CLR, its bits on four lights and on into a probe. The buses under the rows of chips (CLK and
CLR) cross the wires up into the chips through splitters, as the planes do. A memory starts holding
whatever it settled in, as a real one powers up: CLR clears it.

**Typing a number**, the save "pinpad demo": a pinpad into "number entry", and on onto a 9-digit
numeric display.

- "number entry": D0..D9, K, and CLR in, as the pinpad gives them, and the 63 segments out, as the
  numeric display takes them: the encoder, its bits with K and CLR into "digits 9", and on through
  "bcd 9 to 7 segment", in a row. The calculator does the same in its own way, since its K goes
  through the AND that refuses a tenth digit, and its digits also go to the slots and the
  accumulator.

- "digits 9": B0..B3 (a digit's bits), K, and CLR in; at each rising K every digit moves one place
  left and the new one comes in as digit 0; CLR clears them. Four "shift register 9"s, one per bit;
  bit b of digit k comes out as B<b>D<k>, bit by bit.
- "bcd 9 to 7 segment": those 36 in, in the same order, and the 63 segments out, a..g of digit 0
  first, as the numeric display takes them: a "bcd to 7 segment" per digit, fed through the crossbar,
  which takes each digit's four bits out of the bit-by-bit order. "bcd 10 to 7 segment", the
  calculator's for its sum, takes 10 digits digit by digit (B0D0..B3D0, B0D1, ...).

Type digits and they come in at the right; C clears them, and so does OK when it is done. Past nine
digits the oldest goes out at the left; the calculator refuses the tenth instead. The digits start
holding whatever they settled in: C first.

### Earlier calculator device

The next section documents the device generated by the test tools. For the bundled
modular calculator, use [the player guide](GUIDE.md#import-the-modular-calculator).

**The calculator**, the save "calculator demo", is a device: its face holds on top its pinpad, a
third as wide as its widest display and centered over it, and beside it AC, the switch SUB, and the
compute button; under them its four numeric displays in a column (entry, the number being typed; A
and B, the two numbers kept; and =, the result, its leftmost digit a minus sign); it has no pins, and its circuit is behind its gear. Two numbers of up to nine digits
are typed on the pinpad, each kept when OK is pressed; compute adds them, or subtracts B from A
while SUB is on. Its circuit is built by `BuildCalculator` and made a device of itself
(`BuildCalculatorDevice`): its bits run on relays A0..A31, B0..B31, S0..S31, and NEG, which are no
pins, so the panel's boxes, which read the top's lights, stay empty for it. The tests also build it
flat, at the top, with those as lights where the panel reads them, the compute button or the
panel's Compute taking them, and SUB an In port. It is folded in three rows, each under the one
before and from the same left, about 1.7 times as wide as it is tall (it may be up to 2.25): 1 to 3
on top, 4 and 5 in the middle, 6 at the bottom, the buses running down between them each in a
channel of its own:

1. the pinpad, K through an AND that refuses a tenth digit (once digit 8 is no longer 0), the
   encoder, and a pack of 8 (B0..B3, K, CLR, OK, and AC, a button that clears everything: AC goes
   into CLR through an OR, crossing OK's row through a splitter, and on to "control");
2. "digits 9" above and "accumulator" below, each fed by an unpack of that bus: the digits as typed,
   and the same number in binary;
3. the number being typed, decoded onto a 9-digit display;
4. slot A, fed by the digits' and the bits' buses down from the first row, its digits decoded onto a
   display and its bits on lights, packed on a bus of 32;
5. slot B, fed by what slot A passes on, likewise, its bits packed on a bus of 33 after its
   passed-on CLR;
6. the two buses down to unpacks left of "add or subtract 32", B's into its upper half and A's into
   its lower (SUB from its switch under it, an In port flat and a power source in the device), "result
   register", "magnitude 32", its bits on lights S0..S31 and NEG, "binary to bcd 32", "bcd 10 to 7
   segment", and the display; NEG runs under them to the minus sign's segment g.

- "accumulator": d0..d3 (a digit), K, and CLR in; at each rising K its 32 bits E become E * 10 + d;
  CLR clears them. "times ten" (an "adder 32" of E * 8 and E * 2), "plus digit" (an "adder 32"), and
  "register 32" in a row, the register's bits back over the top into "times ten".
- "slot": a number's 36 digit bits and 32 bits in, LOAD, NEXT, and CLR; it takes them when LOAD
  rises, and CLR clears it. It also passes what came in on to the next slot, NEXT as that one's
  LOAD: slot B's buses would otherwise have to close slot A in, and A's bits could not reach the sum
  without crossing a wire. A "register 36" and a "register 32".
- "control": OK and AC in, LOADA, LOADB, and CLR out. A "t flip-flop" that turns over when OK falls,
  so the OKs go to A, B, A, ...: LOADA is OK while it is 0, LOADB while it is 1; AC clears it and the
  slots.
- "add 3": a BCD digit in, out the digit plus 3 when it is 5 or more; an AND plane ("add 3
  products") and an OR plane ("add 3 sums").
- "binary to bcd 32": 32 bits in, their 10 digits out, digit by digit. Double dabble without a
  clock: the bits come in one by one from the top, the highest first, each moving the digits' rows
  one row down through a staircase of jogs, and before each move an "add 3" stands on every digit
  that can be 5 or more: 144 of them.
- "add or subtract 32": "invert b if sub" (B xor SUB, 32 XORs) and "add with carry in" (an "adder
  32" with SUB as its Cin) in a row: A + B, or A + not B + 1 = A - B in two's complement.
- "result register": a "register 32" with its CLK and CLR on top, clocked through a NOT by the
  compute button: it takes the result when the button falls, once the circuit has settled, so a
  result is never taken before SUB's switch has gone through.
- "magnitude 32": "invert if negative" (each bit xor bit 31) and "add if negative" (bit 31 as Cin)
  in a row: the result's size, and NEG, its bit 31.

Every set of bits that goes to two places goes on a bus, so no two wires cross. A loaded calculator
holds whatever its memories settled in: AC first, then type. Built flat, each key takes the deepest
path through the circuit, some 150 to 560 steps with its chips sealed (3 to 9 s at the default speed,
0.2 to 0.6 s at sixteen times); as the device, every wire of it is sealed, so its circuit settles each
step of a press at once, and a key takes a few steps. Nine digits each make results from -999999999 to 999999999 + 999999999
= 1999999998, which fit in 32 bits of two's complement and ten digits: nothing overflows, and the
calculator has no Cout.

**The adders**, each a template and a save: "adder 4", "adder 8", "adder 16", and "adder 32", with
the demos "adder 4 demo" (9 + 6), "adder 8 demo" (100 + 55), "adder 16 demo" (40000 + 25000), and
"adder 32 demo" (3000000000 + 1000000000). The 4- and 8-bit adders ripple through full-adder chips;
the 16-bit one is two 8-bit chips, the low one's Cout into the high one's Cin, and the 32-bit one two
16-bit chips. The panel's A and B boxes take their widths from the switches (A0 to A31).

**The 8-bit adder**, the save "adder 8 demo": a half adder (an XOR and an AND), a full adder of two
half-adder chips and an OR, and an 8-bit ripple adder of eight full-adder chips, between 17 switches
(Cin, A0 to A7, B0 to B7) and 9 lights (S0 to S7, Cout), set to 100 + 55 = 155. Click the switches
to add other numbers, and X on the chip to take it apart and watch the carry ripple through the
full adders. `examples/templates/` holds the adders', the codec's, the memories', and the
calculator's templates; `logic-tests --write-adder` and `--write-saves` also put them in the
player's templates folder, so they are on the Templates page.

## Simulation speed

Use the switches and keypads on the circuit to enter numbers. Read the lamps, displays
and the example panel to check the results. The old decimal input boxes are disabled
during normal play.

The toolbar slider sets the signal's speed, from a sixteenth to sixteen times the default, on a
logarithmic scale, and shows how long a wire takes then (0.1 s at the default, 1.6 s at the
slowest). The game starts paused at the normal speed, one times. It runs the circuit's own time slower or faster, gates and wires alike: at a sixteenth, a
step every sixteen frames; at sixteen times, sixteen steps a frame. So a circuit does the same at
every speed, only slower or faster: a flip-flop that holds at one speed holds at all. The 8-bit adder
settles 255 + 1 in 1840 frames at the slowest, 115 at the default, and 8 at the fastest; a carry
through all 32 bits of the 32-bit adder takes 402 steps (6.7 s at the default, 0.4 s at the
fastest). **Pause** (Space) stops the circuit's time, **Run** starts it
again, and **Step** (.) runs one step of a paused circuit. Under them, **show wires** hides every
wire, those inside chips too, and the pieces that only route them (splitters, relays, and buses'
packs and unpacks), or shows them again: hidden, they still carry their signals, each in its time,
so a circuit does the same either way. **slow wires**, under it, switches between the slider's two
ends: ticked, every wire takes 1.6 s and a signal arrives only when its color reaches the end, so the
whole circuit runs slowly enough to follow each path; unticked, the fastest. The slider sets any
speed between, and the box is ticked whenever the slider is at its slow end.
At low speeds, wire fill advances between simulation steps using the remaining fraction of circuit
time. This changes presentation only: inputs receive signals on the same simulation steps as before.
Pause freezes that fraction too, and Step advances one complete simulation step.
Visible wires inside sealed chips replay their computed wave transitions over the same circuit
time, including nested chips. This is a visual trace of the sealed evaluation; it does not change
the chip's simulation model or the timing of its output pins. Hidden internal wires do not queue
visual traces.
In a revealed chip, input port bodies sit against the input wall and output port bodies against
the output wall, aligned with the external pins. Internal wires connect directly to these ports;
there are no additional wall-to-port links. Docking follows resizing, rotation, mirroring, and
nesting without changing stored authoring coordinates or circuit timing. Inspecting a locked chip on its own
and exploding it retain its authored layout.

Consecutive signal steps in one World update share temporary lists and a queue of marked pieces.
Every step still runs, including wire travel, clocks, presses, and probe samples. The batch reads
direct `PieceState::dirty` writes once at its boundary; internal changes use `MarkPieceDirty`.
The single-step `StepSignals` call reads direct flags on every call.

## Saves

The active library is `saves-v2\` in the game's folder of player files
(`%APPDATA%\LogicSandbox\saves-v2\` on Windows). A previously absent library starts with exactly
two chip files: **half adder** and **full adder**. The full adder references two half adders.
Initialization adds no bundles, demos, expanded templates, or remembered circuit. Existing roots
are left alone on later launches, including deliberate edits/removals. Original `saves\` and
`templates\` folders are preserved and are not automatically imported. See
[the starter kit record](docs/starter-kit-2026-10-20.md).

An explicit Save still writes the usual two JSON forms under the active root (paths below are
relative to `saves-v2\`):

- the library: one circuit's own level per file, the pieces and wires right in it, each chip in it
  written as an empty box naming its circuit (a reference), shelved by what the circuit is:
  - `chips\<name>.json`: reusable logic, with or without nested chips (the half adder,
    latches, adders, registers, and slot);
  - `devices\<name>.json`: a part with interface pieces at its top, a device;
  - `circuits\<name>.json`: a whole circuit, saved with nothing selected.

  Saving a circuit writes it and every circuit inside its chips, down to the gates, each once, each
  on its shelf (a copy of the same name on another shelf goes): saving the adder's demo writes
  "adder 8 demo" in circuits, and "adder 8", "full adder", and "half adder" in chips.
  Loading resolves the references on every shelf, so a circuit improved later is what every circuit
  using it loads; one that names a circuit missing from the library loads nothing, and says which.
  Older library files in `templates\` and parts in `circuits\` remain readable. Listing saves
  never moves or rewrites them; an explicit save shelves that name using the current rules.
- `bundles\<name>.json`: the circuit and every circuit it uses, once each, in one file, which
  loads without the library. Load calls these **Portable packages** and keeps their group collapsed
  initially: they are portable copies with dependencies, rather than another type of circuit.

Load groups content by use, independently of its folder: **Circuits** are whole saved canvases;
**Devices** are reusable designs with controls or displays directly in them; **Chips** are other
reusable logic, regardless of nesting. Both Devices and Chips use **Insert contents**: loading
does not automatically wrap them in a chip. The separate Templates hotbar and T shortcut still
create/place named chip templates. Each Load row shows its action, top-level piece/wire counts,
and input/output counts; these are not expanded entity counts. The browser captures editing and
camera input while open. In narrow windows it displays on its own to keep the list readable.

The game always opens a fresh workbench. Press Ctrl+O to choose a saved design. Only the
screenshot tool can opt into reopening the last save with `--reopen-last on`.
Load uses metadata at the head of each file
when available. A package supplies its own root metadata, even if a same-named library circuit
exists. Legacy packages with a different key order may need a full read; older parts stored in
`circuits\` without a device flag need their component kinds read for classification.

A save is the selection (its pieces, and the wires between them), or with nothing selected the whole
circuit; a lone chip selected is saved as what it holds. A lone piece the hotbar already gives (a
gate, a port, a source, a lamp, a relay, a clock) is never saved: Save says so before asking for a
name, as T does for templates. Two chips of one name that hold different circuits are refused. The
message says where the files went. Each circuit file is a set of entities as the engine writes them,
with the meta `{"kind": "circuit", "name", "whole", "device", "pieces", "wires", "inputs", "outputs",
"uses"}`; a bundle is `{"format": "logic-circuit-bundle", "version": 1, "root", "meta", "circuits":
{name: circuit}}`. The added metadata is optional for legacy files; the bundle version remains 1.
If a selected save changes its replacement/insertion mode after listing, loading refuses it before
changing the current circuit and asks you to reopen Load.

See [the Load browser delivery](docs/load-browser-2026-10-20.md) for compatibility and verification.

### Developer-generated saves

These older test fixtures are separate from the built-in Examples tab. Use a temporary
`PIXIE_USER_DATA` directory when regenerating them to keep personal files separate.

The saves "lamp demo" (stage 1's circuit), "devices demo", "bus demo", "keypad to display demo",
"memory demo", "pinpad demo", "calculator demo", and the four adders' demos are made by `logic-tests --write-saves examples/saves
examples/templates`, which puts them in the player's saves and copies them to `examples/saves/`, and
the adders', the codec's, the memories', and the calculator's templates to `examples/templates/`,
all but "binary to bcd 32": some 70 MB as a template, every chip in it written out whole, it is kept
only as a circuit of the library, in `examples/saves/chips/`. In the editor's viewport, Ctrl + S also saves the project's scene, since the editor saves on Ctrl + S
whatever has focus: two different files, so nothing is lost.

## The project

- `LogicSandbox.pixie` and `scenes/start.scene`, its start scene, empty. `scenes/adder8.scene`: the
  8-bit adder's demo as a scene, made by `logic-tests --write-adder scenes/adder8.scene
  examples/templates`, which also makes the templates in `examples/templates/` and the player's
  templates folder. `scenes/main.scene`: stage 1's circuit, two sources into an AND and the AND into
  a lamp through a bend, made by `logic-tests --write-scene scenes/main.scene` with the tests'
  gestures. The editor opens and saves the start scene.
- `examples/saves/` and `examples/templates/`: the demos' saves and the templates, as
  `logic-tests --write-saves examples/saves examples/templates` makes them; not in the repository for
  now (ignored), made where the game is built.
- `assets/`: from the shared resources, never edited here: the `logic-gates` sprites (`vdr cp
  [logic,sprite] ./assets/`), `gates.json` (`vdr cp gates.json ./assets/`), and Inter with its
  license (`vdr cp inter ./assets/`). The world draws the 256-pixel sprites, the bar the 32-pixel
  ones.
- `src/`: the game, built as the static library `LogicSandbox-game`.
  - `Pieces`: what a piece is, its truth table, its look, and its pins, at the anchors of
    `gates.json` turned and mirrored with the piece (`SpritePoint`), or on a box's sides.
  - `Chips`: a placed template as a chip, the `Inside` and `Chip` components, the content's place in
    the World (`PlaceContents`, hiding a sealed chip's content with the engine's `visible`, and
    placing the viewed chip's at full size), the inside view (`ViewChip`, `OnView`), and exploding a
    chip.
  - `GateShapes`: `gates.json`, built into the game by `CMakeLists.txt`, so it is never read at run
    time.
  - `Wires`: routes (horizontal and vertical runs through the bends, rounded by the engine's
    `Path`), the wiring rules, moving wires with their pieces, and removing wires and bends.
  - `Library`: the saves: a circuit and the circuits inside it into the library and a bundle
    (`SaveToLibrary`), the Load menu's list (`ListSaves`), loading with references resolved down to
    the gates (`LoadFromLibrary`), and New (`ClearCircuit`).
  - `Saves`: copy and paste, as sets of entities pasted under new scene IDs, and templates
    (`CountPins`, `SaveTemplate`, `ListTemplates`, `PlaceTemplate`).
  - `Signals`: one step of the circuit, which does not depend on the order entities are visited in:
    clocks, chips and their ports, and wires measured in world units.
  - `Sandbox`: the player's gestures, the pins, the selection and its box, the wire being drawn, the
    bar, the toolbar, and the messages.
  - `Panel`: the A and B boxes, Compute and Reset, the result and its overflow, and the signal's
    speed, on the screen layer, reading the input before the sandbox.
  - `LogicSandboxProject`: the `Project` the engine runs.
- `tests/`: the game's own tests (`logic-tests`), with the engine's test harness copied in. They
  keep their saves in a temporary folder of their own (`PIXIE_USER_DATA`), never the player's.
  `Adder.hpp` builds the adders' templates and demos, `Codec.hpp` the encoder's and the decoder's,
  wired by `Crossbar.hpp` so no two wires touch, `Calculator.hpp` the digits, their display, the
  accumulator, and the slot, `CalculatorDemo.hpp` the calculator whole, and
  `Result.hpp` the sum or difference, its sign, and its digits, `Memory.hpp` the latches, flip-flops,
  registers, and counter, for the tests and `--write-saves`. `logic-tests --only <text>` runs the
  tests whose name holds `<text>`.
- `docs/plans/`: the plans the work followed.

`Piece`, `Wire`, `Inside`, and `Chip` are the scene's components; what a signal is doing is the
game's and is not saved.

## Reuse the circuit library

`LogicSandbox::Circuit` is a static C++ library. The LogicSandbox player and authoring module use its
circuit rules and save loader. In another Pixie project, configure the SDK, then add the library
directory and link the game's target:

```cmake
add_subdirectory("${LOGIC_SANDBOX_SOURCE_DIR}/circuit" "${CMAKE_CURRENT_BINARY_DIR}/logic-circuit")
target_link_libraries(MyGame-game PRIVATE LogicSandbox::Circuit)
```

Include `<logic_circuit/Circuit.hpp>` and keep one `logic_circuit::Circuit` per independent
simulation. Pass the bytes of a portable save bundle to `LoadBundle`, or the bytes of a saved
`.scene` to `LoadScene`. Use `Endpoints` to find controls and indicators by kind and label. The
chip name helps distinguish nested controls. Set inputs between calls to `Step`, then read indicator,
display, or probe pins with `ReadSignals`. The first tick settles the circuit, and subsequent ticks
preserve the simulator's propagation delays. The default tick is 1/60 second.

Endpoint IDs and borrowed endpoint views belong to the current load. A successful reload replaces the
simulation and invalidates them. A failed load keeps the previous circuit. The library also retains
the sandbox's editing and library-save implementation for the existing authoring interface. Its
public header is aimed at operating authored circuits.

The public C++ header exposes no Pixie entities or worlds. Pixie remains a private implementation
dependency, and consumers build with the selected SDK toolchain. A future DLL can wrap the same
operations with opaque handles, explicit string lengths, and caller-owned output buffers. For a
working consumer example, see `tests/CircuitRuntimeTests.cpp`.

## Build, play, and test

Set `PIXIE_SDK_ROOT` in your environment to the installed PixieEngine SDK folder containing
`sdk.json`. The project records its portable SDK requirement in `.pixie-code/sdk.json`. For SDK
0.6.0.0, use the Windows x64 authoring profile, Visual Studio 2026 with MSVC 19.52.37029.0, and
Windows SDK 10.0.26100.0. Run the following from this folder in a Visual Studio Developer
PowerShell:

```powershell
cmake -S . -B build/sdk-0.6 -G "Visual Studio 18 2026" -A x64 `
    "-DPIXIE_SDK_ROOT=$env:PIXIE_SDK_ROOT" -DPIXIE_SDK_PROFILE=authoring `
    -DCMAKE_CONFIGURATION_TYPES=Release "-DCMAKE_SYSTEM_VERSION=10.0.26100.0" `
    "-DPIXIE_OUTPUT_ROOT=$($PWD.Path)/bin/sdk-0.6"
cmake --build build/sdk-0.6 --config Release --parallel
ctest --test-dir build/sdk-0.6 -C Release --output-on-failure
& .\bin\sdk-0.6\Release\LogicSandbox.exe
```

The Release folder also contains `LogicSandbox-module.dll`. To preview the game code in
PixieEditor, run `PixieEditor --sdk <SDK folder> --game <absolute path to the module>` from the
project folder. With the installed SDK, PixieEditor automatically builds projects that use its
generated CMake template. LogicSandbox uses a custom CMake build for its native player, tests, and
tools.

The player takes the engine's options (`--quit-after`, `--screenshot`, `--ups`, ...). The build
stages the SDK runtime beside the player, module, and tools. The game's JSON reader and writer use
nlohmann/json 3.12.0 from `third-party/nlohmann/`.

`bin/sdk-0.6/Release/logic-shot . <out.png> [--zoom z] [--center x,y] [--seconds s] [--size WxH] [--pinpad
keys] [--wires off] [--frames n] [--reveal chip/chip] [--inside chip/chip]` saves a picture of the project as the player
draws it after playing a few seconds, at any zoom and center, rendered in a hidden window: a way to
look at the game without anyone at the computer. `--pinpad C123K` presses the scene's first pinpad's
keys at the start (C, digits, K for OK; A the AC button, = compute). `--reveal slot` reveals the chips
named in place, as their gears do (several paths apart by commas); `--inside "add or subtract 32/add with carry in"` takes the
picture in the inside view, through the chips named, framed as the game frames it. `--frames n` times n frames, the steps and the drawing apart.

The January 1, 2027 programmable CPU release was built and tested against the public PixieEngine SDK
0.6.0.0 from engine commit `24b56ac7e19e1459d8c09b5a3d5903f919b1361f`.
The Release suite passed all 229 game tests and the standalone circuit library consumer test.
The shipping exporter verified the standalone player and its dependencies.

### Handbook and release

Run the following from the project root after building Release. Handbook generation needs
Python 3.11 or newer, ReportLab 4 and the game's screenshot tool. The PDF verifier uses pypdf.
The PDF is already in the repository. Regenerate it only when the teaching material changes.

```powershell
python tools/catalog.py
cmake --build build/sdk-0.6 --config Release --target logic-cpu8
bin/sdk-0.6/Release/logic-cpu8 build/cpu8-example
git diff --no-index --exit-code starter/bundles/cpu8.json build/cpu8-example/cpu8.json
python tools/handbook.py --bin bin/sdk-0.6/Release
python tools/check_handbook.py
& "$env:PIXIE_SDK_ROOT/tools/export/Release/pixie-export.exe" `
    --sdk "$env:PIXIE_SDK_ROOT" --work "$PWD/build/export-work" "$PWD" "$PWD/build/shipping"
python tools/package_release.py --sdk "$env:PIXIE_SDK_ROOT" `
    --manifest "$PWD/build/export-work/export-manifest.json" --export "$PWD/build/shipping" --dist "$PWD/dist"
```

Use fresh export and distribution folders. The packaging tool verifies the shipping manifest,
checks that the bundled circuits match the checkout and reads every file back out of the ZIP.
The result includes the player, third-party notices, handbook, guides, assembly sources and component tables.
The packager also writes a separate `LogicSandbox-CPU8.json` and SHA-256 checksums.
To build a custom portable board, run `bin/sdk-0.6/Release/logic-cpu8 build/my-board programs/custom.asm`
with a fresh output folder. Use the generated `cpu8.json` as a portable save.
For a single experiment, run `bin/sdk-0.6/Release/logic-shot . alu.png --example "try alu" --seconds 1`.
To capture the real CPU after a sequence of clock pulses, use
`bin/sdk-0.6/Release/logic-shot . cpu.png --example "teaching cpu" --pulses 17 --seconds 75`.
To capture an interrupt, use
`bin/sdk-0.6/Release/logic-shot . irq.png --example "8-bit cpu" --irq-at 4 --pulses 13 --seconds 75`.
The tool waits for the physical button and the circuit to settle between pulses.

### Earlier builds

The December 11 Release build used the installed PixieEngine SDK 0.6.0.0 from Engine commit
`915fc69d9e497cd34137ec7f4f1bb2a5ee89d87c`. All 163 game tests passed. The native player and
the module preview in PixieEditor rendered the start menu. The screenshot tool reopened and
rendered a copy of the modular calculator save with 65,944 pieces and 98,018 wires. The SDK exporter
verified the shipping package, and its player launched from the exported folder.

The November 2 Release build used PixieEngine `ae598b6` plus local engine changes,
including the sized `ScreenCanvas::Sprite` export correction and World-scoped native exit requests.
All Release targets built; the full 163-test suite passed after the interaction/menu polish.
`logic-shot --reopen-last on` explicitly reopens the selected save; use `PIXIE_USER_DATA` to select
a private snapshot for measurements. See the [polish record](docs/interaction-polish-2026-11-02.md)
and the earlier [build and performance record](docs/build-performance-2026-11-02.md).

Earlier telemetry integration (2026-10-22) uses PixieEngine `2365251` plus its uncommitted generic
telemetry/debug work. All Release game targets built and the full 151-test suite passed. F3 displays
engine metrics; F4 displays circuit detail. See the [integration record](docs/engine-telemetry-2026-10-22.md).

Earlier scoped verification against PixieEngine `2365251` plus the uncommitted native-player debug
controls (2026-10-20): Release player, game, shot tool, and tests built; all 107 tests passed.
Debug player/tests built and 14 focused tests passed. This working tree integrates the scheduling
candidate with the current junction/slow-wire features and reduces repeated drawing scans.
See the [performance integration record](docs/optimization-integration-2026-10-20.md) for the
exact baseline, checks, measurements, and limits.
The earlier recorded build/test baseline was `dc758e3` (which adds `visible` to drawables).

## What only real input can check

The tests drive the game with input written by hand. Stage 2 was also played with computer use
(the wheel to zoom into the 8-bit adder down to a half adder's gates, clicks on its switches), which
found two of its fixes. These still need a person:

- whether 10 view pixels around a pin is easy to hit, and the 18 pixels a wire snaps from feel right;
- how pins grow under the mouse, and whether lit and dimmed inputs read clearly while wiring;
- how dragging feels on the grid of 16 units, and whether the piece's ghost under the cursor helps;
- whether the hotbar's names on hover, its key numbers, and the help line are readable;
- the junctions: whether a dot 5 pixels across is seen without crowding a busy circuit, whether 6
  pixels around it is easy to hover, and whether the two colors and the tooltip tell the wires apart;
- whether 6 view pixels around a wire is easy to hit, and whether a selected wire, its bends, and the
  selected bend read clearly;
- the signal's pace (0.1 s a wire) and the look of a front running down a wire;
- whether a sealed chip's outputs come when the player expects them, and its pins' labels read;
- whether a chip's gear is easy to find and hit, a revealed chip reads, a double click is found as
  the way to full size, the inside view's framing helps, and the trail reads as a way back out;
- whether ports' labels inside their boxes, and chips' pin labels, are readable when small.

The separate `modular calculator` save keeps Pinpad, AC, SUB and compute outside `calculator core`.
The core receives those signals on real chip input pins and sends BCD/sign outputs to four display
modules, each with its own BCD-to-segment converter. Gears reveal each module locally. Its folded
layout uses rotated logic blocks and bus adapters. The previous progression calculator remains a
separate save. See [modular calculator](docs/modular-calculator-2026-10-21.md) for construction and validation.

## License

The [MIT License](LICENSE) covers the original LogicSandbox code, circuit library, components,
examples, artwork, tools, guides and PDF handbook. Include the copyright and permission notice
when sharing copies or substantial portions of the project. The last page of the handbook
includes the full license so you can share it separately.

Bundled dependencies retain their own notices. See [Inter](assets/inter-license.txt),
[nlohmann/json](third-party/nlohmann/LICENSE.MIT) and the `notices/` folder in the Windows
download for PixieEngine and its dependencies.
