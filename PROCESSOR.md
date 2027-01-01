# LogicSandbox processor lab

The first six sections provide the parts that add, remember and route bits. Section 7 connects them into a machine that can choose its next operation. Everything in this lab runs on ordinary editable circuits. Start with [the player guide](GUIDE.md) for the mouse controls. Use the [component reference](COMPONENTS.md#7-instruction-components) to look up signals or open the [illustrated handbook](output/pdf/LogicSandbox-Handbook.pdf) for pin-by-pin wiring.

This guide covers the 4-bit CPU and a separate two-stage pipeline. The 4-bit CPU runs a program. The two-stage pipeline isolates how instructions move and when they must wait. The microcode and out-of-order exercises are independent extensions. They share concepts and signals with the examples, and you can place each block on its own.

To write programs, [define instructions](CPU8.md#define-your-own-instruction) or [run an interrupt handler](CPU8.md#service-an-interrupt), open **C → Examples → Program an 8-bit CPU**. That machine combines all three stages and uses its own instruction encoding. Press **P** for the editor.

## Run a 4-bit CPU

Can you predict which address will light up next? Press C, choose Examples and open Run a 4-bit CPU. Leave EXT off to read the supplied program.

![After four pulses the accumulator holds 6. The next instruction will jump from address 4 to 3.](docs/handbook/cpu-loop.png)

### Start with one edge

Wait for the initial clear to finish. PC is the program counter and A is the accumulator. Both start at 0. The panel shows 0x15 and LDI 5. Press CLK once and let the wires settle. A changes to 5, PC to 1 and Next to ADDI 3.

### Read the next instruction

Press CLK again for A = 8. The third pulse stores 8 in RAM row 1. The fourth subtracts 2. At the position shown above, the current byte has been decoded but has yet to run. Next refers to the operation that the next rising edge will perform.

### Step at two different scales

One CLK pulse advances the processor by one instruction. Space pauses the simulator. The period key advances one simulation step, which may move only part of a signal through a wire. Resume before trying another clock pulse. CLR restarts the example.

**Inspect** `teaching cpu` · `program counter` · `instruction memory`

## Follow the data path

Double-click the teaching CPU to inspect its gates and chips. Start with one signal path. Press Esc to return one level. Use Advanced and select Systems to place a fresh copy.

```text
PC -> Instruction ROM -> Byte selector -> Decoder
                             ^                |
                          D and EXT           v
A and operand -> ALU -> Result selector -> A register
                   RAM and registers -> Control and data
PC + 1 or branch / jump target -> Next PC selector -> PC
```

### Select one byte

Feed the current four-bit address to the ROM. Use eight multiplexers to select between the ROM and D7 through D0. EXT controls all eight together. The decoder separates the opcode, the argument and the ALU function. Feed the opcode to the control unit with VALID high and STALL low.

### Build the accumulator path

Wire the current A to the first ALU operand. The second comes from the literal or the selected register. Choose the ALU result, the LDI literal or the RAM read value for the next A. WA enables the accumulator register. A store sends the old A to RAM without overwriting A.

### Close the feedback paths

Feed PC + 1 to the sequential input of the next PC selector. The other input receives a relative target, an absolute target or the saved link. Return NEXT to the PC. Share CLK and CLR across the PC, accumulator, RAM, register file and link. The wiring sheet lists every pin on the complete CPU.

**Inspect** `teaching cpu` · `control unit` · `alu`

## Read the instruction set

A byte has eight bits. The high four select an operation. The low four hold its argument. The table uses hexadecimal bytes. Read A through F as digits 10 through 15 in a number.

| Op | Operation | Example | Effect on a clock edge | W |
| --- | --- | --- | --- | --- |
| 0 | NOP | 00 | Advance without a data write | 00 |
| 1 | LDI n | 15 | A becomes 5 | 01 |
| 2 | ADDI n | 23 | A becomes A + 3 | 01 |
| 3 | SUBI n | 32 | A becomes A - 2 | 01 |
| 4 | ANDI n | 46 | A becomes A AND 6 | 01 |
| 5 | XORI n | 55 | A becomes A XOR 5 | 01 |
| 6 | LD row | 61 | Read RAM row 1 into A | 03 |
| 7 | ST row | 71 | Write A to RAM row 1 | 04 |
| 8 | JMP target | 85 | Continue at address 5 | 20 |
| 9 | JZ offset | 92 | If A is zero, skip two bytes | 10 |
| A | JNZ offset | AE | If A is nonzero, go back two from PC + 1 | 10 |
| B | CALL target | BA | Save PC + 1 and go to address 10 | 60 |
| C | RET | C0 | Go to the saved return address | A0 |
| D | PUT R | D4 | Copy A into R1 | 08 |
| E | ALU R | E4 | Add R1 to A | 01 |
| F | HALT | F0 | Hold PC and all stored data | 00 |

### Interpret the operand

The accumulator and PC wrap modulo 16. LD and ST use only bits 1 and 0. PUT and ALU R use bits 3 and 2 for R0 to R3. With opcode E, bits 1 and 0 choose ADD, SUB, AND or XOR in order. PUT ignores those two bits. NOP, RET and HALT ignore the argument.

### Decode the control word

W is hexadecimal. From bit 0 to bit 7 the enables are WA, RD, WR, RWE, BR, JUMP, CALL and RET. HALT is separate. WA writes A. RD and WR read and write RAM. RWE writes a scratch register. BR checks a condition. JMP, CALL and RET all set JUMP.

**Inspect** `opcode decoder` · `function decoder` · `control signal generator`

## Trace all 17 clock pulses

The byte column is hexadecimal. Addresses and values are decimal. Read PC before pressing CLK, then check A and the new PC after the circuit settles. Start with EXT low and pulse CLR.

| Pulse | PC | Byte | Executed | A after | New PC | What changed |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 0 | 15 | LDI 5 | 5 | 1 | Load a literal |
| 2 | 1 | 23 | ADDI 3 | 8 | 2 | Add three |
| 3 | 2 | 71 | ST [1] | 8 | 3 | RAM row 1 keeps 8 |
| 4 | 3 | 32 | SUBI 2 | 6 | 4 | First subtraction |
| 5 | 4 | AE | JNZ -2 | 6 | 3 | Take the branch |
| 6 | 3 | 32 | SUBI 2 | 4 | 4 | Second subtraction |
| 7 | 4 | AE | JNZ -2 | 4 | 3 | Take it again |
| 8 | 3 | 32 | SUBI 2 | 2 | 4 | Third subtraction |
| 9 | 4 | AE | JNZ -2 | 2 | 3 | Last taken branch |
| 10 | 3 | 32 | SUBI 2 | 0 | 4 | Reach zero |
| 11 | 4 | AE | JNZ -2 | 0 | 5 | Fall through |
| 12 | 5 | 61 | LD [1] | 8 | 6 | Recover the stored 8 |
| 13 | 6 | BA | CALL 10 | 8 | 10 | Link becomes 7 |
| 14 | 10 | 21 | ADDI 1 | 9 | 11 | Run the subroutine |
| 15 | 11 | C0 | RET | 9 | 7 | Use the link |
| 16 | 7 | D4 | PUT R1 | 9 | 8 | R1 becomes 9 |
| 17 | 8 | E4 | ADD R1 | 2 | 9 | Low four bits of 18 |

### Why does the loop end?

At address 4, E is the four-bit displacement 1110. In two's complement that means -2. The branch target is 4 + 1 - 2 = 3. After the fourth subtraction A is zero. The conditional branch then leaves PC at 5.

### Why does it stop at 2?

The last addition computes 9 + 9 = 18. Only four bits fit, so the displayed value is 0010. Address 9 contains F0. HALT rises as soon as this instruction is selected. An extra clock leaves PC and A unchanged.

**Inspect** `branch target generator` · `return address register` · `teaching cpu`

## Enter a program by hand

Turn EXT on to use the eight D switches. The preset byte is 0x23. You can supply a different instruction at each step. The external switches keep their positions until you change them.

| Step | D7 to D0 | Byte | Operation | Expected result |
| --- | --- | --- | --- | --- |
| 1 | 0001 0100 | 14 | LDI 4 | A becomes 4 |
| 2 | 0010 0011 | 23 | ADDI 3 | A becomes 7 |
| 3 | 0111 0010 | 72 | ST [2] | RAM row 2 holds 7 |
| 4 | 0011 0010 | 32 | SUBI 2 | A becomes 5 |
| 5 | 0110 0010 | 62 | LD [2] | A returns to 7 |
| 6 | 1101 1000 | D8 | PUT R2 | R2 holds 7 |
| 7 | 1110 1011 | EB | XOR R2 | A becomes 0 |
| 8 | 1111 0000 | F0 | HALT | PC stays at 7 |

### Set the byte before the edge

Press CLR first. The D0 switch at the top has weight 1 and D7 at the bottom has weight 128. To enter 0x14, switch on D4 and D2 only. Wait for the panel to say LDI 4. Pulse CLK once. Repeat for each row above.

### Try a different ending

Replace step 7 with E8, binary 1110 1000. That selects ADD R2 instead of XOR R2. The result is 14. Try E9 for subtraction or EA for AND. Compare your answer before pressing CLK.

### Return to the built-in program

EXT replaces the byte currently seen by the decoder. It leaves the ROM unchanged. While EXT stays high the same switches feed every address. Turn EXT off to resume at the current PC, or press CLR after lowering EXT to restart from the first instruction.

**Inspect** `teaching cpu` · `instruction field extractor` · `register file`

## Isolate fetch and decode

Try the Instruction fetch unit in Advanced. Then try the Instruction buffer. Finally place both on one bench to see why the next stage needs a valid bit.

| Step | EN | REDIR | TGT | PC after | I after | Meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Clear | 1 | 0 | 0 | 0 | 15 | First byte |
| Clock | 1 | 0 | 0 | 1 | 23 | Advance one address |
| Clock | 0 | 0 | 6 | 1 | 23 | Hold the same address |
| Clock | 0 | 1 | 6 | 6 | BA | Redirect wins over hold |
| Clock | 1 | 0 | 6 | 7 | D4 | Fetch alone advances sequentially |

### Connect a one-byte buffer

Wire I0 through I7 to D0 through D7 of the buffer. Share CLK and CLR. Raise PUSH, leave POP and FLUSH low and feed READY back to the fetch unit's EN. With REDIR low, clear both chips. The first edge captures 0x15 and advances PC to 1. The next edge holds both because the full buffer is waiting.

### Consume and replace

Raise POP while PUSH stays high. READY becomes high. Clock once. The old instruction leaves, Q becomes 0x23 and PC advances to 2. A simultaneous read and write preserves throughput. To test a deeper buffer, put two bytes in the instruction queue and pop them in order.

### Decode what was accepted

Feed Q to the instruction field extractor. For 0x23 the high nibble is 2 and the low nibble is 3. Connect OP to the opcode decoder and check Y2. The function decoder selects addition and the operand decoder marks a literal. Interpret the fields only when VALID is high.

**Inspect** `instruction fetch unit` · `instruction buffer` · `instruction field extractor`

## Compare two control strategies

The teaching CPU generates a control word directly from the opcode. Try the Microcode sequencer separately to watch one control routine take several clock edges.

| Row U | W in hex | Micro-operation | Next row |
| --- | --- | --- | --- |
| 0 | 01 | Fetch the instruction | 1 |
| 1 | 02 | Read operands | 2 |
| 2 | 04 | Execute the ALU operation | 3 |
| 3 | 08 | Write the result | 4 |
| 4 | 10 | Test Z | 5 when clear, 6 when set |
| 5 | 20 | Advance sequentially | 0 |
| 6 | 40 | Redirect | 0 |
| 7 | 80 | Stop | 7 |

### Start with the simpler sequencer

Try Instruction sequencer. After CLR the phase is FETCH. Each edge advances to DECODE, EXEC and back to FETCH. HOLD freezes the phase. These are timing signals. Attach a control unit to gate actual writes.

### Follow a microbranch

Try Microcode sequencer with EN high. Clock four times to reach U = 4. Change Z without pulsing CLK and watch NEXT. Row 5 advances sequentially and row 6 redirects. The following pulse returns either path to 0. Read the independent Microcode ROM at address 7 to see a self-loop.

### Keep the two words distinct

This table uses one bit per micro-operation. Its W and the opcode control word have different meanings. To hold a micro-operation, feed the ROM's W, NEXT and TEST to D, ADDR and TEST on the microinstruction register. Use EN to capture them together.

**Inspect** `instruction sequencer` · `microcode rom` · `microcode sequencer`

## Make a branch decision

A control transfer involves two questions. Is the condition true? If it is, where should the next instruction come from? Test the two answers independently before wiring them together.

| SEL | PASS | Question about the saved flags |
| --- | --- | --- |
| 0 | 1 | Is the operation unconditional? |
| 1 | Z | Was the result zero? |
| 2 | NOT Z | Was it nonzero? |
| 3 | C | Was there a carry or no borrow? |
| 4 | NOT C | Was the carry flag clear? |
| 5 | N | Is the high result bit set? |
| 6 | V | Did signed arithmetic overflow? |
| 7 | N XOR V | Was the left signed operand smaller after a comparison? |

### Separate stored and live flags

Place the Condition code unit, Flags register and Condition evaluator. Connect Z, N, C and V in order. Use QZ, QN, QC and QV for the evaluator. Subtract 1 from binary 1000, which is -8. The wrapped result is 7. Both N = 0 and V = 1 matter. Capture the flags and select 7 to see PASS = 1.

### Calculate a backward target

The teaching CPU tests the current A directly for zero. Try Branch controller with VALID high, OP = 10 and Z low. TAKEN rises. In Branch target generator set PC = 4 and OFF = 14 for target 3. Connect that result to TGT on Next PC selector. Use TAKEN for its select pin and 5 for SEQ.

### Call, return and save a link

CALL saves PC + 1 while the jump controller redirects to an absolute address. RET selects the saved RA. The CPU has one return link. For nested calls you would also need a memory of links, stack bounds and a stack pointer. The separate SP chip moves down on PUSH and up on POP.

**Inspect** `condition evaluator` · `branch controller` · `jump controller`

## Keep a request until service

The interrupt and exception chips are independent lab components. The supplied CPU has no automatic interrupt wiring. Build this path alongside the fetch unit to study how a redirect works.

| Action | IRQ | MASK | IE | ACK | Pending | Grant |
| --- | --- | --- | --- | --- | --- | --- |
| Clock requests | 13 | 8 | 0 | 0 | 1101 | None |
| Enable, no edge | 0 | 8 | 1 | 0 | 1101 | 2 |
| Acknowledge on CLK | 0 | 8 | 1 | 1 | 1001 | 0 |
| Unmask, no edge | 0 | 0 | 1 | 0 | 1001 | 3 |
| Acknowledge on CLK | 0 | 0 | 1 | 1 | 0001 | 0 |
| Acknowledge again | 0 | 0 | 1 | 1 | 0000 | None |

### Capture while masked

Clear the interrupt controller. Follow the rows in order. IRQ and MASK are decimal input words. P is the pending bit pattern, read from bit 3 down. Masks affect delivery. A new request is still captured. Lower a serviced IRQ before acknowledging it or the pending bit remains set.

### Connect delivery to fetch

Send ID to the interrupt vector table. ID 3 selects address 15. Wire ADDR to TGT on the fetch unit. AND VALID with an accept switch for REDIR and ACK. Pulse CLK once, then lower accept. The fetch unit displays 0xF0 at this reserved address. Supply a handler before using this as a service routine.

### Save the first fault

The exception controller records the faulting PC and a two-bit cause. With FAULT high, clock PC = 11 and CODE = 2. Change both fields and clock again. EPC and CAUSE still describe the first event. ACK clears VALID. A new FAULT on that same edge replaces the old record.

**Inspect** `interrupt controller` · `interrupt vector table` · `exception controller`

## Pause a pipeline

Press C, choose Examples and open Pause a pipeline. This model shows fetch and two stage registers. It moves real instruction bytes without executing arithmetic or updating data memory.

![After two pulses PC points at byte 2. Decode holds ADDI and execute holds LDI.](docs/handbook/stages.png)

### Fill the stages

Set WAIT, HAZ and REDIR low. Clear the circuit. The first pulse captures LDI in decode. On the second, LDI moves to execute and ADDI enters decode. The display shows the opcode names. Double-click the chip to see the complete byte in each pipeline register.

### Hold or drain

Raise WAIT and pulse CLK. Neither instruction moves. Raise HAZ, lower WAIT and pulse again. Decode and PC hold while execute becomes empty. Lower HAZ and clock. ADDI now reaches execute and ST enters decode.

### Redirect and refill

Set TGT to 6 using TGT1 and TGT2. Raise REDIR, clock once and then lower it. Both stages are empty and PC is 6. Clock again. CALL enters decode. A zero opcode with a high valid bit means NOP. A low valid bit means the slot is empty.

**Inspect** `pipeline lab` · `pipeline controller` · `pipeline register`

## Resolve competing requests

Read this table from top to bottom as a priority rule. Use the first matching row. A pipeline stage can retain its current work, accept a new byte or discard its valid bit.

| Condition | PC | Decode | Execute |
| --- | --- | --- | --- |
| REDIR high | Load TGT | Clear | Clear |
| WAIT high | Hold | Hold | Hold |
| HAZ high | Hold | Hold | Insert bubble |
| Otherwise | Advance | Accept fetch | Accept decode |

### Find a dependency

Try Hazard detection unit. Set LOAD and VALID high. A producer will write RD = 2. Let the next instruction read RA = 2 with USEA high and USEB low. HAZ goes high. Turn USEA off. A matching field no longer stalls the machine because the instruction does not consume it.

### Supply a value early

In Forwarding unit set RS, EX and WB to 2 and enable both writes. SEL = 1 chooses the younger EX value. Turn EXWE off to get SEL = 2 from WB. Turn WBWE off to get SEL = 0 from the register file. Enable a producer only when its data is available. A load still waiting for RAM has no value to forward.

### Connect the cause to the effect

Place Hazard detection unit and Pipeline controller. Feed HAZ to HAZ. Keep WAIT and REDIR low. A match produces IDHOLD and KILLEX together. Attach the stage registers and clock the circuit. To try the same sequence in the pipeline example, substitute its HAZ switch for the detector output.

### Check the highest priority case

Assert all three controls and set TGT = 6. One clock transfers control to 6 and drops both old bytes. Releasing REDIR alone leaves WAIT active. Clear WAIT and HAZ before the refill edge.

**Inspect** `hazard detection unit` · `forwarding unit` · `flush controller`

## Predict direction and destination

A predictor estimates whether a branch will be taken. A target buffer remembers where a previous branch went. The two answers arrive on different wires.

| Training edge | TAKEN | State after | Prediction for next use |
| --- | --- | --- | --- |
| Clear | - | 00 | Sequential |
| 1 | 1 | 01 | Sequential |
| 2 | 1 | 10 | Taken |
| 3 | 1 | 11 | Taken |
| 4 | 1 | 11 | Taken |
| 5 | 0 | 10 | Taken |
| 6 | 0 | 01 | Sequential |

### Train with an actual outcome

Try Branch predictor and leave TRAIN high. Apply each outcome before CLK. The two-bit state saturates at 0 and 3. One unexpected result cannot reverse the strongest prediction. Switch TRAIN off to read the prediction without changing it.

### Create an address collision

Try Branch target buffer. Set WP = 4 and D = 3. Raise WE and clock once. Lower WE, set PC = 4 and check HIT with TGT = 3. Write a new pair WP = 12 and D = 9. The same index now has a different tag. PC = 4 misses, while PC = 12 hits. PC = 5 uses the other line.

### Combine the answers

Connect PRED and HIT to an AND gate. Use it as TAKE on the next PC selector. Wire TGT to the predicted target and SEQ to PC + 1. On a miss the selector advances normally. If a later comparison proves a prediction wrong, supply the correct address and pulse REDIR in the pipeline lab.

### Understand the scope

There is one shared direction counter and a two-entry target buffer. Different branches can train the same counter. No prediction is used by the supplied CPU. The two chips let you study the decision independently.

**Inspect** `branch predictor` · `branch target buffer` · `next pc selector`

## Wait for the right producer

A tag names a pending result. A register number names a programmer-visible location. Separating them lets a consumer wait for one specific result even if a newer operation writes the same register.

| Event | RD | TAG | RENAME | COMMIT | Mapping read at RS = 3 |
| --- | --- | --- | --- | --- | --- |
| First writer | 3 | 0 | 1 | 0 | Valid tag 0 |
| Next writer | 3 | 2 | 1 | 0 | Valid tag 2 |
| Older writer retires | 3 | 0 | 0 | 1 | Still valid tag 2 |
| New writer retires | 3 | 2 | 0 | 1 | Invalid, use register file |

### Rename a destination

Choose Register renaming unit. Clear and clock each row above. A stale commit must leave the younger name intact. A valid mapping to tag 0 differs from an invalid mapping, even when MAP reads zero in both cases.

### Wake a waiting operand

Try Reservation station. Set RDY low, TAG = 2 and PUSH high for one clock. Lower PUSH. Raise SEND, set BUS = 7 and ID = 3. Clock and check that READY stays low. Change ID to 2 and clock again. Q becomes 7 and READY rises. Lower SEND and pulse ISSUE with CLK to consume the slot.

### Pick a ready instruction

Feed FULL and READY from two stations into V0, READY0 and V1, READY1 of the scheduler. The station holds one operand, so use switches for a second station while learning. If both can issue, OLD1 decides which is older. BUSY cancels the grant. Connect each ISSUE line back to its own station.

### Align tag widths

The renamer and station expose two tag bits. The two-slot reorder buffer uses one. When connecting them, restrict assignments to 0 and 1 and tie the upper station tag and ID bits low. Never reuse a live tag for a different result.

**Inspect** `register renaming unit` · `reservation station` · `instruction scheduler`

## Retire in program order

Two instructions can finish in reverse order. The reorder buffer keeps the younger result private until every older instruction has retired. Try Reorder buffer and start with CLR.

| Clock | Inputs held high | D | HEAD | READY | Visible Q |
| --- | --- | --- | --- | --- | --- |
| 1 | PUSH | - | 0 | 0 | 0 |
| 2 | PUSH | - | 0 | 0 | 0 |
| 3 | FINISH, TAG | 9 | 0 | 0 | 0 |
| 4 | POP | - | 0 | 0 | 0 |
| 5 | FINISH | 4 | 0 | 1 | 4 |
| 6 | POP | - | 1 | 1 | 9 |
| 7 | POP | - | 0 | 0 | 0 |

### Complete the younger slot first

For each row, set unlisted control inputs low and press CLK once. Record NEXT before each successful PUSH to obtain the assigned tag. At pulse 3 the younger slot holds 9, but only the oldest result can appear. The early POP at pulse 4 does nothing.

### Connect the retirement unit

Feed the buffer's VALID and READY to the retirement unit. Wire POP and FLUSH back to the buffer. Set WE high and leave WAIT and FAULT low. When the ready head reaches the edge, WRITE enables the destination and POP releases the slot. Use WAIT to inspect a result without consuming it.

### Inject a fault

Recreate the state after pulse 5 with WAIT high. Raise FAULT and lower WAIT. TRAP and FLUSH rise while WRITE and POP remain low. Clock once. Both slots are discarded. An external producer must cancel stale completions before the same tag is reused.

### Know what is external

This is a two-slot teaching model. Destination and fault metadata come from the surrounding circuit. The renamer has no automatic rollback. Clear speculative mappings on a flush and provide a recovery policy before connecting a larger processor.

**Inspect** `reorder buffer` · `instruction retirement unit` · `writeback unit`

## Debug a circuit you changed

Use a known result to separate a wiring fault from a timing mistake. Compare the smallest failing chip with an untouched Try bench. Save copies under different names before rewiring.

| Observation | First check | Expected behavior |
| --- | --- | --- |
| No movement | Pause and clock source | Space resumes. CLK commits one operation. |
| Unexpected byte | EXT and D7 through D0 | EXT low selects the stored program. |
| Repeated operation | EXT or HALT | EXT repeats D. F0 holds PC. |
| Wrong branch | PC used as base | Add the offset to PC + 1. |
| Old instruction | EN, STALL and V | A disabled register keeps its last word. |
| Empty pipeline | IV and EV | Clear and redirect invalidate both slots. |
| No interrupt | IE, MASK and P | A pending bit can wait behind a mask. |
| No result | HEAD, VALID and READY | The oldest unfinished slot blocks retirement. |
| Missing signal | Port names and connections | The live panel needs one unique endpoint. |

### Check timing before changing logic

Keep inputs stable, wait for the wires to settle and pulse CLK once. Wait for a momentary button to release before pressing it again. If you need to see a transition, slow the simulation and use Space and the period key. A high signal can take several wire delays to reach a nested register.

### Preserve a working comparison

Ctrl+S saves the design. It does not capture live memory contents, a partly completed program or pending transfers. Press CLR and replay the same input sequence after reopening a copy. Record the first edge where the expected and observed states differ.

### Decide what to investigate next

For a wrong byte, inspect fetch and decode. For a wrong write, check the control word and the active clock edge. For the right result at the wrong time, look at use bits, producer availability, stage validity and retirement order.

**Inspect** `teaching cpu` · `pipeline lab` · `pipeline controller`
