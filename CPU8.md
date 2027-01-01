# Programming the 8-bit CPU

Open **C → Examples → Program an 8-bit CPU**. This optional [portable circuit](starter/bundles/cpu8.json) contains the processor, two ROM matrices, the sample source and all the chips it uses. It runs offline. Press **P** to edit the program. Select **First sum**, **Load ROM** and **Run** for a short first experiment.

Start with the [four-line program](programs/first-sum.asm), then try [an interrupt handler](programs/interrupts.asm), [two new instructions](programs/custom.asm) or [a loop](programs/countdown.asm). You can open these plain-text files in a text editor and paste their contents into Program ROM. The [player guide](GUIDE.md) explains the bench. The [4-bit lab](PROCESSOR.md) explains the smaller processor and the individual building blocks. Both processors have their own instruction set.

## Follow a word through the CPU

Press C, select Examples and open Program an 8-bit CPU. The Interrupts program is already loaded. On the left is the ROM. The thick line above it carries the eight-bit program address back from the CPU.

![After four clocks the CPU is fetching TICK, decoding LD 0 and preparing to execute ST 0.](docs/handbook/cpu8.png)

### Read the three stages

Fetch shows the word at the program counter (PC). Decode holds the previous fetch. Execute shows the instruction that can change the machine on the next rising edge. The two stage registers can be empty. It takes three pulses for the first instruction to change A, the accumulator.

### Take one cycle or run

F6 or CLK requests one cycle. Wait for the signals to settle between pulses. F5 starts or stops automatic clocking. The clock stops at HALT. CLR clears the CPU and data RAM while preserving the assembled ROM. Space pauses signal simulation. The period key advances one signal step, which can be much shorter than a CPU cycle.

### Find the data

Read A and OUT in decimal and hexadecimal on the processor. A is the working byte. OUT keeps the most recently published byte until another write or reset. Look for the hexadecimal addresses beside each stage. Double-click a case to see its gates. Esc returns one level. H hides the readouts.

**Inspect** `pipeline cpu 8` · `pipeline register` · `program counter`

## Write your first program

Press P or choose Program ROM. The editor pauses the simulator while you work. Each assembled line shows a hexadecimal address, a three-digit hexadecimal word and its twelve bits. Purple rows describe control words.

![Select a source line to split its word into the operation and its operand.](docs/handbook/cpu8-editor.png)

### Start with four lines

Choose First sum. Its lines are LDI 200, ADDI 42, OUT and HALT. Select Load ROM or press Ctrl+Enter. The first two cycles fill the pipeline. The next three load 200, add 42 and publish 242. When HALT reaches Execute, the board holds A = OUT = 242.

### Change one number

Open P again. Change 42 to 60. The editor changes the word from 22A to 23C. Reload and run. The answer is 4 because 260 wraps modulo 256. Try 256 as an operand. The editor points to the error and leaves the working circuit intact.

### Edit safely

Click to place the caret. Use Shift with the arrows to select, or drag across the text. Ctrl+A selects all. Ctrl+C copies the selection or the full source. Ctrl+V pastes plain text. Ctrl+Z and Ctrl+Y undo and redo draft changes. Esc or Cancel discards the draft. Loading a valid program replaces the ROM and resets the machine.

**Inspect** `instruction register` · `adder 8` · `control unit`

## Read the 12-bit instruction set

Eight bits describe a data value or a program address. Four more bits choose the operation. LDI 200 becomes 0001 11001000, written 1C8 in hexadecimal. One clock advances the pipeline. One address holds one entire word.

| Op | Assembly | Word | Effect when executed |
| --- | --- | --- | --- |
| 0 | NOP | 000 | Leave state unchanged. Slots 001–00F can run custom operations. |
| 1 | LDI 200 | 1C8 | Set A to 200. |
| 2 | ADDI 42 | 22A | Add 42 to A. Keep the low eight bits. |
| 3 | SUBI 1 | 301 | Subtract 1 from A, wrapping through 255. |
| 4 | ANDI 15 | 40F | Keep the low four bits of A. |
| 5 | XORI 255 | 5FF | Invert every bit of A. |
| 6 | LD 3 | 603 | Load the byte at RAM address 3 into A. |
| 7 | ST 3 | 703 | Copy A into RAM address 3. |
| 8 | JMP 32 | 820 | Continue at absolute address 32. |
| 9 | JZ 32 | 920 | Jump if A is zero. |
| A | JNZ 32 | A20 | Jump if A is nonzero. |
| B | CALL 32 | B20 | Save the following address and jump. |
| C | RET | C00 | Jump to the saved subroutine link. |
| D | OUT | D00 | Copy A to the output port. |
| E | IRET | E00 | Restore A and the interrupted PC during service. |
| F | HALT | F00 | Hold the current stages. |

### Write a literal or an address

200, 0xC8 and 0b11001000 are the same byte. Bare numbers are decimal. RAM addresses are 0 through 15. Jumps use 0 through 255 or a label such as loop. The PC wraps from FF to 00. Names ignore case. A semicolon or # starts a comment.

### Read raw words carefully

Use .word 0x1C8 to enter an exact bit pattern. Unwritten locations contain F00. Raw LD and ST use the low four address bits. Unassigned extension slots and IRET outside a handler have no effect. The 4-bit example has a different format and relative branches.

**Inspect** `opcode decoder` · `instruction decoder` · `jump controller`

## Define your own instruction

The sixteen opcode families are wired into the CPU. Opcode zero reserves fifteen extra slots for operations you define. The assembler builds a separate control ROM. A custom instruction occupies one program word and executes in one stage.

| Directive | Slot word | Control | Result |
| --- | --- | --- | --- |
| .op TICK 1 ADD 1 OUT | 001 | A01 | Increment A and publish the new byte. |
| .op LIGHT 2 OR 128 OUT | 002 | E80 | Set bit 7 and publish the result. |
| .op TURN 3 ROL OUT | 003 | F00 | Rotate A left once and publish. |
| .op CLEAR 4 SET 0 | 004 | 100 | Clear A while preserving OUT. |
| .op DEC 5 SUB 1 | 005 | 301 | Decrement A. |
| .op LOW 6 AND 15 | 006 | 40F | Keep bits 0 through 3. |
| .op FLIP 7 XOR 255 | 007 | 5FF | Invert A. |

### Pick a name and a free slot

Write .op TICK 1 ADD 1 OUT on its own line, then use TICK wherever you want that action. A definition occupies no program address. Each name and slot must be unique. Use letters, digits and underscores in names of up to 20 characters. Start with a letter or underscore.

### Decode the control word

TICK fetches 001. Control row 1 supplies A01, binary 1 010 00000001. The first bit requests OUT. The next three select SET, ADD, SUB, AND, XOR, OR or ROL with codes 1 through 7. The low byte supplies a constant. ROL moves bit 7 to bit 0 and takes no constant. F00 on U means ROL with OUT. F00 on I means HALT.

### Build a new behavior

Choose Custom op, load and step. LDI 1 gives A = 1. LIGHT gives 129. TURN gives 3. Change the mask from 128 to 64 and run again. The results become 65 and 130. A different data path, such as a multiplier, requires adding gates and a selection signal to the processor itself.

**Inspect** `pipeline cpu 8` · `adder 8` · `mux 2`

## Trace a load dependency

Choose Interrupts, load the program and keep IRQ0 through IRQ3 and WAIT low. Each row shows the settled board after the indicated number of rising edges. An empty slot cannot write a register or RAM.

| Edge | Fetch | Decode | Execute | A | OUT | What just happened |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 00 LDI | empty | empty | 0 | 0 | Reset |
| 1 | 01 ADDI | 00 LDI | empty | 0 | 0 | First word enters decode |
| 2 | 02 ST | 01 ADDI | 00 LDI | 0 | 0 | Both registers are valid |
| 3 | 03 LD | 02 ST | 01 ADDI | 200 | 0 | LDI writes A |
| 4 | 04 TICK | 03 LD | 02 ST | 242 | 0 | ADDI writes A |
| 5 | 05 HALT | 04 TICK | 03 LD | 242 | 0 | ST writes RAM. HAZ rises |
| 6 | 05 HALT | 04 TICK | empty | 242 | 0 | LD finishes. Decode waits |
| 7 | 06 HALT | 05 HALT | 04 TICK | 242 | 0 | TICK receives the loaded byte |
| 8 | 07 HALT | 06 HALT | 05 HALT | 243 | 243 | TICK writes A and OUT |

### Forward an arithmetic result

ADDI needs the result of LDI before the next register read. The forwarding unit selects the value from the execute ALU. The accumulator uses tag zero. A dependent operation can enter Execute on the same edge that writes A.

### Insert a bubble for RAM

The bypass carries ALU results. LD obtains its byte through another path. HAZ holds the PC and Decode for one edge and clears the valid bit in Execute. On the next edge TICK receives the new A. Raise WAIT before edge 6 and clock manually to see both stages hold. Lower it to let the load finish.

### Recognize a flush

A taken jump, branch, interrupt or return discards both younger instructions. FLUSH lights before the redirecting edge. Watch IV and EV clear together. The next fetch comes from the target, and the pipeline needs two cycles to refill.

**Inspect** `hazard detection unit` · `forwarding unit` · `pipeline controller`

## Service an interrupt

Reload Interrupts. Keep IE high. Pulse CLK three times. Raise IRQ0 for pulse 4, then lower it before pulse 5. A short toggle entirely between rising edges cannot set a pending bit.

![At edge 13 the handler has published 99. IRET will resume at 02 and restore A to 242.](docs/handbook/cpu8-irq.png)

### Watch the request cross the boundary

Edge 4 stores the request while ADDI finishes. Edge 5 accepts it before ST writes. The CPU saves A = 242 and the address of the oldest unfinished instruction, 02. It clears both stage-valid bits and fetches the vector at FC. ISR lights while the handler runs.

### Follow the handler

The vector contains JMP 32. Edge 8 redirects to hexadecimal 20. The handler loads 99, stores it at RAM address 1 and publishes it. At edge 13 the display reads 99. Edge 14 executes IRET. A returns to 242 and fetching restarts at 02. RAM and OUT keep the handler's changes.

### Resume the main program

Press F5. The interrupted ST now completes once. The processor reloads the stored byte and executes TICK. A and OUT reach 243. If the handler keeps repeating, lower the IRQ switch. A high input requests service again even on the acknowledgement edge.

**Inspect** `interrupt controller` · `interrupt vector table` · `pipeline register`

## Write a handler and a loop

The assembler resolves names after it assigns addresses. A label marks the next word without occupying memory. A vector places a jump at a reserved address without moving the main program.

| Source line | Location | Word | Purpose |
| --- | --- | --- | --- |
| .op STEP 1 SUB 1 OUT | U1 | B01 | Define a decrement that publishes. |
| .vector 0 service | FC | 820 | Map IRQ0 to the handler. |
| LDI 3 | 00 | 103 | Begin at three. |
| loop: STEP | 01 | 001 | Count down and show the result. |
| JNZ loop | 02 | A01 | Repeat while A is nonzero. |
| HALT | 03 | F00 | Stop with A and OUT equal to zero. |
| .org 32 | — | — | Place the next word at hexadecimal 20. |
| service: LDI 99 | 20 | 163 | Set a visible marker. |
| OUT | 21 | D00 | Send 99 to the port. |
| IRET | 22 | E00 | Restore A and fetch the interrupted word. |

### Try a different vector

IRQ0 through IRQ3 use FC, FD, FE and FF. The highest pending number wins. IE low masks delivery while requests still accumulate. An unassigned vector contains HALT. Give every enabled interrupt a vector or keep that input low. A duplicate address, even through .org, is a build error.

### Know what the CPU preserves

Interrupts do not nest. Pending requests wait until the handler returns. The saved address is Execute's PC when valid, otherwise Decode's PC, otherwise the current fetch address. A request in a load bubble therefore resumes at the waiting instruction. Normal code and the handler each have one CALL link. A second call in the same context overwrites it.

### Change the experiment

Change the initial value to 5. Run with all requests low. OUT counts down from 4. Use F6 to stop between edges, raise IRQ0 for one edge and lower it. Find the two instructions discarded by IRET. Enter a second .vector for IRQ3 and try both requests together.

**Inspect** `branch controller` · `return address register` · `next pc selector`

## Rebuild or share the machine

The board uses ordinary logic gates, storage cells and editable wires. The simulator can run the portable circuit with the assembly text removed. The text lets the editor rebuild the ROM and recover your instruction names.

| Path | Connect | Check |
| --- | --- | --- |
| Program address | PC0..7 through an eight-lane bus to ROM PC0..7 | After reset the address is 00. |
| Instructions | ROM I0..11 to the matching CPU pins | I11..8 select the opcode. |
| Extension controls | ROM U0..11 to the matching CPU pins | Opcode zero selects a defined slot. |
| Input switches | IRQ0..3, IE and WAIT | Only IE starts high. |
| Buttons | CLK and CLR | Clear before clocking a fresh circuit. |
| Data lights | A0..7 and OUT0..7 | Bit 0 has weight one. |
| Status lights | IV, EV, HAZ, PEND, ISR, FLUSH, HALT | IV and EV mark occupied stages. |

### Build up from section 7

Two program counters and two next-PC selectors form the address path. Each pipeline bank stores PC, operand, both high nibbles and a control byte. Execute also captures the forwarded accumulator. The control unit qualifies writes. Four pairs of 4 × 4 RAMs supply sixteen bytes. Inspect the processor wiring sheets for exact pin assignments.

### Change hardware deliberately

Double-click Program ROM to inspect the address decoders, selected product terms and OR trees. Unwritten words default to HALT. Loading source builds a fresh matrix and leaves the CPU core intact. Save any manual wiring edits before replacing that ROM. To add a new primitive, build a result path in the CPU, connect its select line and update the assembler's encoding.

### Save the whole bench

Click empty space and press Ctrl+S. Choose a new name. Ctrl+O reopens the saved board and P reopens its source. Share its single JSON file from the bundles folder. Signals and partially executed instructions are transient. CLR starts a fresh run. Opening the built-in example always gives you the original program.

**Inspect** `pipeline cpu 8` · `ram 4x4` · `interrupt controller`
