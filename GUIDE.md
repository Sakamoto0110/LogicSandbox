# LogicSandbox player guide

LogicSandbox began with a concrete question. Can a player build a circuit from a few parts and see exactly why a lamp lights? The first goal on PixieEngine was to place power sources, gates, lamps and relays, then wire an output to an input. Reusable chips made the next step possible. A pair of gates becomes a half adder, two half adders can form a full adder, and full adders can be chained to add a byte.

The sandbox keeps that progression open. You can inspect a working example, change one part, predict the result and check it. The [component table](COMPONENTS.md) describes all 137 families. The [illustrated handbook](output/pdf/LogicSandbox-Handbook.pdf) includes a build and check for each family, plus pin assignments extracted from the actual chips. The [processor lab](PROCESSOR.md) follows an instruction from the program counter to a stored result.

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
| Advanced | 85 entries including controllers, caches, arithmetic units, 48 instruction components and two complete systems | Choose **Try** on ALU. Change OP0 to turn 5 + 2 into 5 - 2. |
| Examples | 14 complete circuits, from a lamp to a calculator and two CPUs | Open **Write to RAM** or **Program an 8-bit CPU**. |

Type a name, category or function. Counts update on every tab. **Tab** and **Shift+Tab** move between tabs without losing the query. **Delete** clears the search and topic. Use the wheel, Page Up, Page Down, arrow keys, Home or End to browse.

On **Advanced**, narrow the list with **Fetch**, **Decode**, **Control**, **Flow** or **Pipeline**. **Systems** shows the two assembled processors' circuits. **All** restores the full tab while preserving the search text. If the window is too small for the topic buttons, type a group name instead.

- **Click a card** or press **Enter** to select a part. Click the canvas to place copies and use Esc to stop.
- **Try** or **Shift+Enter** opens a test bench with the part already wired. All 137 chips and eight gates support this. Basic gates run at 1x, individual chip trials at 4x and the two complete processor labs at 16x. Change the speed with the slider.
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
| Run a 4-bit CPU | Leave EXT off. Press CLK once per instruction. | A starts at 0, becomes 5, then 8 and eventually stops at 2. |
| Pause a pipeline | Pulse CLK twice. Raise WAIT and clock again. | Decode holds ADDI while execute holds LDI. |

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

## Run a 4-bit CPU

Open **C → Examples → Run a 4-bit CPU**. Wait for the initial clear to finish. Use **H** if the live panel is hidden. It shows the current address PC, the byte in hexadecimal, the operation that will execute on the next edge, the accumulator A and the redirect and halt signals. The program is stored in 16 ROM locations. The processor has a four-bit accumulator, four scratch registers, four RAM rows and a one-level return link.

1. Leave **EXT** off. Press **CLK** twice, waiting between presses. The first instruction loads 5. The next adds 3.
2. Clock twice more. RAM row 1 now contains 8 and A contains 6. The byte at PC = 4 is **0xAE**, a conditional jump back two positions relative to PC + 1.
3. Continue one clock at a time. The processor counts down to zero, reloads 8, calls a subroutine, saves 9 in R1 and adds it to itself. After 17 pulses PC = 9, A = 2 and HALT = 1. The low four bits of 18 are 0010.
4. Press **CLR** to restart. Raise **EXT** to use the D switches instead of the ROM. The preset is 0x23, so two pulses from a cleared state give A = 6. Switch EXT off and clear to return to the original program.

The [processor lab](PROCESSOR.md) contains the [instruction set](PROCESSOR.md#read-the-instruction-set), a [complete trace](PROCESSOR.md#trace-all-17-clock-pulses) and a [program you can enter by hand](PROCESSOR.md#enter-a-program-by-hand). Open page 8 of the PDF for links to all 15 lessons. The tables on pages 27 and 28 lead to the 48 component builds.

## Pause a pipeline

Choose **C → Examples → Pause a pipeline**. This second circuit shows stage movement and validity. It has no arithmetic writeback. Pulse CLK twice with the control switches low. The next fetch address is 2, decode holds ADDI and execute holds LDI.

- **WAIT** holds both stages and the PC on the next edge.
- **HAZ** with WAIT low holds decode and the PC while inserting an empty execution slot.
- **REDIR** loads TGT and clears both valid bits even when the other controls are high. Lower REDIR and clear WAIT and HAZ before refilling.

Try the [branch predictor](PROCESSOR.md#predict-direction-and-destination) or [reorder buffer](PROCESSOR.md#retire-in-program-order) independently under **Advanced → Pipeline**. Double-click a chip to follow its wiring. The examples and all the individual components use the same simulator as your own designs.

## Program an 8-bit CPU

Choose **C → Examples → Program an 8-bit CPU**. The board starts with the [interrupt demo](programs/interrupts.asm). Press **P**, choose **First sum** and click **Load ROM**. Press **F5** to run to HALT. A and OUT should both show 242. **CLR** resets the CPU and data RAM while keeping the program. **F6** or **CLK** advances one clock cycle. Allow each cycle to finish.

To make an instruction of your own, press **P**, choose **Blank** and paste these four lines with **Ctrl+V**.

```asm
.op TICK 1 ADD 1 OUT
LDI 41
TICK
HALT
```

The first line gives a name to control slot 1. It tells the CPU to add one and publish the result. The next three lines are the program. **LDI 41** loads the accumulator. **TICK** selects slot 1. **HALT** stops the clock. Press **Ctrl+Enter** to load and **F5** to run. A and OUT should read 42. Try replacing ADD 1 with XOR 255. The answer changes to 214.

The [assembly guide](CPU8.md) covers the sixteen opcode families and [fifteen custom slots](CPU8.md#define-your-own-instruction). The editor shows the 12 bits for each word. You can combine an existing operation with a constant and an optional output write. A new calculation that needs different hardware requires wiring it into the CPU. Open [First sum](programs/first-sum.asm), [Custom op](programs/custom.asm), [Countdown](programs/countdown.asm) or [Interrupts](programs/interrupts.asm) in a text editor to see each complete program.

For an interrupt, load **Interrupts** again. Leave IE on, clock three times, turn IRQ0 on for clock 4 and switch it off before clock 5. At clock 13, OUT shows 99. The handler returns on clock 14. Run to HALT to see 243. The [cycle trace](CPU8.md#service-an-interrupt) shows why the interrupted instruction runs only once.

The example ships in the player. To import the separate release file, put `LogicSandbox-CPU8.json` in `%APPDATA%\LogicSandbox\saves-v2\bundles\` under an unused filename and open **Ctrl+O → 8-bit cpu**. Use a version of the player with the Program ROM editor. Click empty space and press **Ctrl+S** to save the whole board under a new name. Reopen it and press **P** to edit the saved source.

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
