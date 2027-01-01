# LogicSandbox player guide

LogicSandbox began with a concrete question. Can a player build a circuit from a few parts and see exactly why a lamp lights? The first goal on PixieEngine was to place power sources, gates, lamps and relays, then wire an output to an input. Reusable chips made the next step possible. A pair of gates becomes a half adder, two half adders can form a full adder, and full adders can be chained to add a byte.

The sandbox keeps that progression open. You can inspect a working example, change one part, predict the result and check it. The [component table](COMPONENTS.md) describes all 89 families. The [illustrated handbook](output/pdf/LogicSandbox-Handbook.pdf) includes a build and check for each family, plus pin assignments extracted from the actual chips.

## First light

1. Extract the Windows archive and keep the folders beside `LogicSandbox.exe`. Start the player and choose **Start sandbox** or press **Enter**. The bench starts empty, paused at 1x. Your saved designs remain available under **Ctrl+O**.
2. Press **1** and click the canvas to place a switch. Press **Esc** to release the tool. Press **2**, place a lamp to its right and release the tool again.
3. Click the solid output dot on the switch, then the input ring on the lamp. Click empty space along the way to add bends. Each input accepts one source. Each output can feed several inputs.
4. Press **Space** to run. Toggle the switch. A yellow wire carries a high signal. Pause and press **.** repeatedly to follow it. A wire takes 0.1 simulation seconds, regardless of length.
5. Open **C → Examples → First light**. Confirm replacing your circuit. Switch B on to light the lamp, then switch A off. Both inputs must be high at the same time.

A crossing between wires from different outputs is a visual junction. The signals stay independent. Hover over the junction to identify the routes. To branch one signal, start a new wire from the same output dot.

## Find, place or try a component

Press **C** or click **Catalog**. You can also open the catalog from the start menu.

| Tab | Contents | A useful first experiment |
| --- | --- | --- |
| Basic | 20 entries including sources, gates, ports and one-bit storage | Choose **Try** on XOR and test all four input pairs. |
| Intermediate | 55 entries including selectors, buses, arithmetic, registers, ROM, RAM and SRAM | Search for `register` and clock a four-bit word into storage. |
| Advanced | 35 entries including dual-port memory, controllers, caches, ALU, FP4 and vector units | Choose **Try** on ALU. Change OP0 to turn 5 + 2 into 5 - 2. |
| Examples | 11 complete circuits, from a lamp to the modular calculator | Open **Write to RAM** and follow the exercise below. |

Type a name, category or function. Counts update on every tab. **Tab** and **Shift+Tab** move between tabs without losing the query. **Delete** clears the search. Use the wheel, Page Up, Page Down, arrow keys, Home or End to browse.

- **Click a card** or press **Enter** to select a part. Click the canvas to place copies and use Esc to stop.
- **Try** or **Shift+Enter** opens a test bench with the part already wired. All 87 chips and eight gates support this. Basic gates run at 1x and chip trials run at 4x. Change the speed with the slider.
- **Examples** and **Try** ask before replacing a nonempty circuit. Cancel keeps your work. Ctrl+Z can undo the import. Opening a built-in design leaves your personal saves untouched.
- **H** hides or restores the example panel. Larger windows show the signals and a short exercise. The calculator has its own physical displays.
- Double-click a chip to inspect it. Click its gear to reveal it in place. **Esc** returns one level. **E** unlocks the current instance. Inspect the chip before changing a wire so you can compare the old and new behavior.

## Learn from the examples

| Example | What to try | Expected observation |
| --- | --- | --- |
| First light | Enable both switches. | The AND gate lights the lamp. |
| Compare three gates | Set A and B high together. | AND and OR are high. XOR is low. |
| Add two bits | Start with both inputs high. | Carry and Sum read 10, meaning two. |
| Hold a bit | Raise E and D, lower E, then lower D. | Q stays high. |
| Capture and count | Press CLR, set D, then pulse CLK. | The flip-flop samples D and the counter advances. |
| Send a byte | Toggle I0 and hover over the bus. | The same bit reaches both output banks. |
| Read a ROM | Try addresses 00, 01, 10 and 11. | The words are 3, 5, 10 and 12. |
| Write to RAM | Store different words at addresses 0 and 1. | Changing the address recalls each word independently. |
| Add two bytes | Set all eight A bits and only B0. Keep Cin low. | The low byte wraps to 0 and Cout rises. |
| From key to digit | Press 5. | Four bits read 0101 and the display shows 5. |
| Modular calculator | Enter two operands with OK and press compute. | The displays show the operands and result. |

## Write and read memory

Choose **Examples → Write to RAM**. The circuit contains four 4-bit words. A0 is the low address bit. D0 is the low data bit. Read a word from its highest numbered bit down to zero.

1. Pulse **CLR** and wait for the button to release. Leave A1 and A0 low. D2 and D0 are already on, so D3 through D0 are 0101.
2. Raise **WE**, wait for the signals to settle and pulse **CLK** once. The selected word now holds 5.
3. Turn **A0** on. After the read path settles, this new address shows 0. Raise **D3** to make 1101. Pulse CLK again to store 13.
4. Lower WE and switch A0 back and forth. You can read 5 and 13 without clocking the register again. CLR clears every word.

Double-click the RAM. The address decoder gives one register permission to load. Every other register feeds its output back to its input. All share a clock. A selector for each bit reads the addressed word continuously. Changing address while the clock is high cannot create an extra write edge.

For comparison, **ROM** holds words in its wiring. **SRAM** uses transparent latches, so lower WE before changing its address. **Dual-port RAM** has two independent read/write ports. When both write the same address, B wins and CLASH is high. **FIFO** returns the oldest word and **LIFO** returns the newest. Push 3 and 7 into each and compare Q before popping.

## Import the modular calculator

Choose **Explore examples** at startup or **C → Examples → Modular calculator**. The player reads the bundled design from `starter/bundles/calculator.json`. No separate download, account, developer tools or personal save is needed. Its 65,944 pieces and 98,018 wires take longer to construct than the small examples. The simulation starts at 16x.

1. Press **AC** and wait. Leave **SUB** off.
2. On the physical keypad, press **1**, **2**, **OK**, **3**, **OK**. Wait for the A and B displays to settle at 12 and 3.
3. Press **compute**. The result display shows 15. Turn SUB on, press compute again and verify 9.
4. Double-click **calculator core** and follow one signal into a smaller chip. Use the wheel to zoom, middle drag to pan and Esc to return. **Home** frames the circuit.

A new session starts empty even after this example. Use **Ctrl+O** for a personal saved copy.

## Build, save and share

Place labeled input and output ports around the region you intend to reuse. Select one piece and press **L** to name it. Label related bits A0, A1 and so on. Drag a selection box around the parts and press **T** to create a template. **Tab** outside the catalog opens your own templates. The **Build chip** tool draws an editable boundary. Use **Finish chip** to save it under a distinct name.

| Action | Result |
| --- | --- |
| Ctrl+S with a selection | Save the selected circuit and its internal wiring. |
| Ctrl+S after clicking empty space | Save the whole bench. Choose a distinct name to keep older work. |
| Ctrl+O | Open your library. Whole circuits replace the canvas. Reusable parts can be inserted. |
| Ctrl+Z, Ctrl+Y | Undo or redo circuit edits. Time and writes to disk are separate. |
| Ctrl+N | Start a new empty circuit. Save anything you want to keep first. |
| R, F, Delete | Rotate, mirror or remove the current selection. |
| Right-click a clock or bus adapter | Set pulses per simulation second or choose 1–16 bus lanes. |
| F4 | Toggle circuit timing and activity details. |

Windows stores personal files in `%APPDATA%\LogicSandbox\saves-v2\` and `templates-v2\`. A fresh personal library starts with a half adder and a full adder. The catalog reads the shipped `starter` folder independently. To share a design, copy its single JSON file from `saves-v2\bundles\` into the other player's bundles folder under an unused filename and reopen Load. A package carries its own dependencies. A normal library save can also write its named dependencies, so give edited chips distinct names.

Saves preserve the design, labels and settings. Propagating signals, typed digits and live memory contents restart. Initialize sequential circuits with CLR or their documented write sequence before evaluating them.

## Model boundaries

These are small teaching circuits. The tri-state buffer uses a data bit plus explicit DRIVE and Z indicators. Connect two sets of Y and DRIVE to A/EA and B/EB on **Bus resolver**. Ignore its Y when Z or CONFLICT is high. The FPU uses finite E2M1 values with four bits and saturation at magnitude 6. The synchronizer models two clocked samples. Analog electrical behavior is outside this simulator. The [component reference](COMPONENTS.md) gives widths and behavior for every family.
