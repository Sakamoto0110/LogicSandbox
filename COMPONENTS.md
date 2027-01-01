# LogicSandbox component reference

The seven sections cover **137 component families**. Open the catalog with **C**, choose the indicated tab, type the part name and click the canvas to place a copy. Double-click a chip to inspect the circuit. Choose **Try** for a wired experiment, or **Shift+Enter** on a selected gate or chip. Additional widths and instruments are available.

Read [the guide](GUIDE.md) for the first experiments and controls. The tables below describe the actual teaching models. Each numbered bit starts at 0 for the least significant bit. For example, A3 through A0 equal 0101 for 5. Unsigned arithmetic is the default. Signed integers use two's complement. A clocked write occurs on a rising edge. Pulse CLR before using a chip with a clear pin and allow signals to settle before changing the clock.

**Electrical model.** A wire carries Boolean data or a packed word. Disconnection is explicit in DRIVE and Z. Connect the Y and DRIVE pins of two tri-state buffers to A/EA and B/EB of the bus resolver. Ignore Y if Z or CONFLICT is high. Physical high impedance, propagation tolerances and analog faults are outside this model.

**Floating point.** FP4 has one sign bit, two exponent bits and one fraction bit. Magnitude codes 000 through 111 represent 0, 0.5, 1, 1.5, 2, 3, 4 and 6 in order. Bit 3 negates the magnitude. Both input zero signs are accepted. The output zero is positive. There are no infinities or NaNs. Try 0011 and 0100 for 1.5 and 2. With MUL high, expect 0101 for 3.

## 1. Fundamental logic

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| AND | Basic | AND | High if every input is high. |
| OR | Basic | OR | High if any input is high. |
| NOT | Basic | NOT | Invert a bit. |
| NAND | Basic | NAND | Invert the AND result. |
| NOR | Basic | NOR | Invert the OR result. |
| XOR | Basic | XOR | Two inputs differ. |
| XNOR | Basic | XNOR | Two inputs match. |
| Buffer | Basic | Buffer | Copy a bit after a gate delay. |
| Tri-State Buffer | Basic | Tri-state buffer | Binary encoding. EN=0 sets Z=1 and DRIVE=0. Use Y with DRIVE on the bus resolver. A single wire cannot carry Z. |
| Constant | Basic | Constant | No input. An open inverter input supplies HIGH, then a second inverter supplies LOW. |
| Clock | Basic | Clock | Runs at a selectable rate. A rising edge updates clocked chips. |
| Input | Basic | Input port | Click an unwired input to toggle it. In a chip it becomes a pin. |
| Output | Basic | Output port | Indicator, pass-through and chip output pin. |

## 2. Combinational logic

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Half Adder | Basic | Half adder | A + B gives S and carry C. |
| Full Adder | Basic | Full adder | A + B + Cin gives S and Cout. |
| Half Subtractor | Intermediate | Half subtractor | A - B gives D and Borrow. |
| Full Subtractor | Intermediate | Full subtractor | A - B - Bin gives D and Bout. |
| Multiplier | Intermediate | Multiplier | Four AND partial products and two half adders. A, B are unsigned 2-bit words. P is 4 bits. |
| Divider | Advanced | Divider | Four restoring divide stages. B=0 raises DIV0 and gives Q=0, R=A. |
| Comparator | Intermediate | 1-bit comparator | LT, EQ and GT compare A with B. |
| Multiplexer (MUX) | Intermediate | 2-to-1 multiplexer | Select A or B with S. A four-input variant is also included. |
| Demultiplexer (DEMUX) | Intermediate | 1-to-2 demultiplexer | S routes D to Y0 or Y1. |
| Encoder | Intermediate | Decimal encoder | One of D0-D9 becomes a four-bit decimal code. |
| Priority Encoder | Intermediate | Priority encoder | Encode the highest active input. Y=0 and VALID=0 for an empty request. |
| Decoder | Intermediate | 2-to-4 decoder | A1,A0 select exactly one of Y0-Y3. |
| Barrel Shifter | Intermediate | Barrel shifter | D is 4 bits. S is a 2-bit distance. RIGHT=0 moves left. Fill the vacated positions with zero. |
| Rotator | Intermediate | Rotator | D is 4 bits. S is a 2-bit distance. RIGHT=0 moves left. Wrap discarded bits. |
| Sign Extender | Intermediate | Sign extender | Extend 4 bits to 8 by copying the sign bit. |
| Zero Extender | Intermediate | Zero extender | Extend 4 bits to 8 by copying zeros into the upper half. |
| Parity Generator | Intermediate | Parity generator | Append P to give a four-bit word even parity. |
| Parity Checker | Intermediate | Parity checker | ERR is the XOR of the four data bits and P. Even numbers of bit errors can pass. |
| Leading Zero Counter | Advanced | Leading zero counter | Count zeros from D3. An all-zero word gives 4. |
| Trailing Zero Counter | Advanced | Trailing zero counter | Count zeros from D0. An all-zero word gives 4. |
| Population Counter | Intermediate | Population counter | Count high bits in D3–D0. N ranges from 0 to 4. |
| Bit Reverser | Intermediate | Bit reverser | Mirror four bits. D0 becomes Y3 and D3 becomes Y0. |
| Bit Mask Generator | Intermediate | Bit mask generator | N=0 gives 0000. N=1,2,3 give 0001,0011,0111. N>=4 gives 1111. |

## 3. Sequential logic

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| SR Latch | Intermediate | SR latch | Cross-coupled NOR gates. Keep S and R from being high together. |
| D Latch | Basic | D latch | Q follows D while E is high, then holds. |
| SR Flip-Flop | Intermediate | SR flip-flop | S=R=0 holds Q. S sets and R resets on the rising edge. Both high resets. |
| D Flip-Flop | Basic | D flip-flop | Capture D on a rising edge. |
| JK Flip-Flop | Intermediate | JK flip-flop | J sets, K clears, both toggle and neither holds. |
| T Flip-Flop | Intermediate | T flip-flop | Toggle on a rising edge if T is high. |
| Register | Intermediate | 4-bit register | Capture D0-D3 together. Load-enabled, 8-bit and 32-bit variants are available. |
| Shift Register | Intermediate | 8-bit shift register | SI enters Q0 and moves toward Q7. |
| Register File | Advanced | Register file | RA and RB read independently. WE stores D at WA on CLK. A and B follow the read addresses. |
| Counter | Intermediate | 4-bit counter | Count rising edges modulo 16. |
| Up/Down Counter | Intermediate | Up/down counter | EN counts. DOWN reverses direction, modulo 16. |
| Ring Counter | Intermediate | Ring counter | After CLR, the first edge seeds 0001. Rotate one 1. |
| Johnson Counter | Intermediate | Johnson counter | Invert Q3 and shift it into Q0. Eight states. |
| Linear Feedback Shift Register (LFSR) | Advanced | LFSR | Feedback from Q3 XOR Q2. Cycle through 15 states. The all-zero state seeds itself on CLK. |
| Frequency Divider | Intermediate | Frequency divider | Divide the input frequency by 2, 4, 8 and 16. |
| Edge Detector | Intermediate | Edge detector | Report a sampled rise or fall for one clock cycle. |
| Pulse Generator | Intermediate | Pulse generator | Sample TRIG low before retriggering. Overlapping pulses merge. |
| Synchronizer | Advanced | Synchronizer | STAGE1 samples D. Q receives that value on the next edge. Analog metastability is outside the model. |
| Finite State Machine (FSM) | Advanced | Finite state machine (FSM) | Three-state Moore machine. IDLE waits for START. RUN waits for DONE. ACK returns to IDLE. |

## 4. Memory and storage

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| ROM | Intermediate | ROM · 4 × 4 bits | A1,A0 select the hardwired words 3, 5, 10, 12. |
| RAM | Intermediate | RAM · 4 × 4 bits | Read by address. WE and rising CLK write D. CLR resets every word. |
| SRAM | Intermediate | SRAM | Two rows of D latches. Hold A and D stable while WE is high. Lower WE before changing A. Write both rows before reading. |
| Dual-Port RAM | Advanced | Dual-port RAM | Four 4-bit words. A and B address independent read/write ports. WA and WB commit DA and DB on the same edge. CLASH marks a write collision. |
| FIFO | Advanced | FIFO | Q shows the oldest word. POP on empty and PUSH on full do nothing. Simultaneous requests pop first, then push. |
| LIFO | Advanced | LIFO | Q shows the newest word. POP on empty and PUSH on full do nothing. Simultaneous requests pop first, then push. |
| Circular Buffer | Advanced | Circular buffer | WE appends D on CLK. NEXT wraps modulo 4. AGE=3 reads the oldest retained word. Unfilled rows read zero after CLR. |
| Memory Bank | Advanced | Memory bank | Eight 4-bit words. BANK is the high address bit and A1,A0 select a row. |
| Memory Controller | Advanced | Memory controller | Hold REQ and WR stable until CLK. WE or RD is active before the edge. ACK then lasts a cycle. Sample REQ low to rearm. |
| Cache | Advanced | Cache | A0 indexes a 4-bit line and A1 is its tag. CLK with FILL stores D. INV invalidates the indexed line and wins over FILL. Misses read zero. |
| Cache Controller | Advanced | Cache controller | Read-through controller. Pulse REQ and hold the address. On a miss FETCH remains high until READY. Present fill data before that edge. |

## 5. Buses and routing

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Bus | Intermediate | Bus | Four individual inputs and outputs. Open the chip to see a real packed bus between the adapters. |
| Bus Splitter | Intermediate | Bus splitter (unpack) | Separate a bus into individual bits. Match the merger width. |
| Bus Merger | Intermediate | Bus merger (pack) | Collect parallel bits. Connect the thick output to one or more matching splitters. |
| Bus Transceiver | Advanced | Bus transceiver | Separate 4-bit receive and drive pins. OEA or OEB marks the driven side. EN=0 disconnects both sides logically. |
| Bus Arbiter | Advanced | Bus arbiter | Combinational fixed priority. G is one-hot or zero. A continuous high-priority request can starve lower requests. |
| Bit Selector | Intermediate | Bit selector | S1,S0 choose one of four bits. |
| Bit Extractor | Intermediate | Bit extractor | Take two bits starting at S. Zero fill above D3. |
| Bit Inserter | Intermediate | Bit inserter | Replace D[S] with BIT. Keep the other three bits. |
| Crossbar Switch | Advanced | Crossbar switch | SX and SY each select A=0 or B=1. Broadcast, swap or pass through. |
| Serial-to-Parallel Converter | Intermediate | Serial-to-parallel converter | Shift SI into Q0. Send the most significant bit first. |
| Parallel-to-Serial Converter | Intermediate | Parallel-to-serial converter | Clock with LOAD high. Read SO before each subsequent shift with LOAD low. Zero fills the top bit. |

## 6. Functional units

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Arithmetic Logic Unit (ALU) | Advanced | Arithmetic logic unit (ALU) | Modulo 16. C is carry on add, no-borrow on subtract and zero for logic. Z marks zero and N is the sign bit. |
| Floating Point Unit (FPU) | Advanced | Floating point unit (FPU) | Two 4-bit operands. MUL=0 adds, MUL=1 multiplies. Selection trees implement finite E2M1, ties to even, saturation at ±6 and OV on overflow. |
| Address Generation Unit (AGU) | Advanced | Address generation unit (AGU) | A = B + 2*I + D modulo 16. I is unsigned 2-bit and D is signed 2-bit. |
| Load/Store Unit (LSU) | Advanced | Load/store unit (LSU) | Local 4 × 4 RAM. Rising CLK with VALID and STORE writes D at A. A load captures that word into Q. DONE samples VALID. |
| Multiply-Accumulate Unit (MAC) | Advanced | Multiply-accumulate unit (MAC) | On enabled CLK, Q becomes Q + A*B modulo 16. A and B are unsigned 2-bit values. |
| Integer Multiplication Unit | Advanced | Integer multiplication unit | Two's complement. Each operand is in -2 to 1. P is the exact signed 4-bit product. |
| Integer Division Unit | Advanced | Integer division unit | R takes the sign of A. DIV0 gives Q=0 and R=A. -8 divided by -1 wraps to -8 with OV high. |
| Vector Processing Unit (VPU) | Advanced | Vector processing unit (VPU) | A and B each hold two unsigned 2-bit lanes. Y is the 5-bit sum of the two pairwise products. |
| SIMD Execution Unit | Advanced | SIMD execution unit | One SUB bit controls both 2-bit lanes. Each lane wraps modulo 4. No carry passes between lanes. |
| Branch Execution Unit | Advanced | Branch execution unit | NZ=0 takes a branch on zero. NZ=1 takes it on nonzero. Add the 4-bit relative displacement modulo 16 when taken. |
| Condition Code Unit | Advanced | Condition code unit | Z zero, N negative, C carry or no-borrow, V signed overflow. SUB selects subtraction. |
| Writeback Unit | Advanced | Writeback unit | MEM selects M over R. WA copies RD. WE requires VALID and EN. Connect D, WA and WE to the register file. |

## 7. Instruction components

Start with **Examples → Run a 4-bit CPU** and **Examples → Pause a pipeline**. The two complete systems also appear as placeable chips in Advanced. See the [processor guide](PROCESSOR.md) for the instruction format, program and timing. Open [Program an 8-bit CPU](CPU8.md) in Examples to combine the pipeline, interrupt controller and programmable instruction slots in a single circuit.

### 7.1. Instruction fetch

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Program Counter (PC) | Advanced | Program counter (PC) | Four address bits. EN loads D on the next rising edge. CLR returns to address zero. |
| Program Counter Incrementer | Advanced | Program counter incrementer | NEXT = (PC + 1) modulo 16. WRAP is the carry out. |
| Next PC Selector | Advanced | Next PC selector | TAKE chooses TGT over sequential address SEQ. |
| Instruction Memory | Advanced | Instruction memory | Combinational ROM. Bytes in hexadecimal order are 15 23 71 32 AE 61 BA D4 E4 F0 21 C0 F0 F0 F0 F0. |
| Instruction Register (IR) | Advanced | Instruction register (IR) | One 8-bit instruction. EN low holds all bits together. |
| Instruction Fetch Unit (IFU) | Advanced | Instruction fetch unit (IFU) | The output byte always corresponds to PC. A redirect takes priority over a disabled sequential fetch. |
| Instruction Buffer | Advanced | Instruction buffer | PUSH writes only when READY. POP consumes a valid byte. FLUSH empties the buffer on CLK and blocks a simultaneous write. |
| Instruction Queue | Advanced | Instruction queue | Two synchronized nibble FIFOs form a two-byte queue. A simultaneous pop opens space on the same edge. |

### 7.2. Instruction decode

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Instruction Decoder | Advanced | Instruction decoder | WA writes the accumulator. STORE writes RAM. BR tests the accumulator. JUMP includes CALL and RET. F halts. |
| Opcode Decoder | Advanced | Opcode decoder | Y0 through Y15 are one-hot. Select exactly one line with OP3 through OP0. |
| Function Decoder | Advanced | Function decoder | Opcodes 2 to 5 imply functions 0 to 3. Opcode E uses F. ACTIVE is low outside these operations. |
| Instruction Field Extractor | Advanced | Instruction field extractor | I7..I4 form OP. I3..I0 form ARG. The upper pair of ARG is R and the lower pair is F. |
| Operand Decoder | Advanced | Operand decoder | The fields are always wired through. IMM, MEM and REG identify which data operand is meaningful. |
| Immediate Generator | Advanced | Immediate generator | SIGN copies bit 3 into bits 4 through 7. With SIGN low those bits are zero. |
| Addressing Mode Decoder | Advanced | Addressing mode decoder | NONE covers NOP and HALT. ABS uses a target. REL uses a signed offset from PC + 1. LINK reads the return address. |
| Register Address Decoder | Advanced | Register address decoder | R is the two-bit index. If EN is low every select line is low. |

### 7.3. Instruction control

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Control Unit (CU) | Advanced | Control unit (CU) | PCEN and the eight enables require VALID, no STALL and an opcode other than F. A valid F asserts HALT. |
| Control Signal Generator | Advanced | Control signal generator | W0..W7 are WA, RD, WR, RWE, BR, JUMP, CALL and RET. HALT has its own line. |
| Control Word Register | Advanced | Control word register | Connect W0..W7 to D0..D7. EN low keeps the previous word. CLR removes every enable. |
| Instruction Sequencer | Advanced | Instruction sequencer | A three-state controller. CLR selects FETCH. HOLD repeats the current phase. |
| Microcode ROM | Advanced | Microcode ROM | W selects fetch, read, ALU, write, test, increment, redirect or stop. Row 4 tests Z. Row 7 loops. |
| Microinstruction Register | Advanced | Microinstruction register | EN captures twelve bits on one edge. The low eight are control signals, the next three are the address and the last bit enables the test. |
| Microprogram Counter | Advanced | Microprogram counter | EN enables a step. LOAD selects D over U + 1. CLR always returns to row zero. |
| Microcode Sequencer | Advanced | Microcode sequencer | With EN high the sequence is 0, 1, 2, 3, 4, then 5 or 6 and back to 0. Z selects row 6. |

### 7.4. Instruction flow

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Status Register | Advanced | Status register | Q0..Q3 represent interrupt enable, mode, error and busy. Each bit has an independent write mask. |
| Flags Register | Advanced | Flags register | WE samples the four flags together. A disabled write preserves the previous comparison. |
| Condition Evaluator | Advanced | Condition evaluator | SEL 0..7 chooses always, Z, not Z, C, not C, N, V or signed less than (N XOR V). |
| Branch Controller | Advanced | Branch controller | VALID qualifies both BR and TAKEN. BR identifies a conditional instruction even if its condition fails. |
| Branch Target Generator | Advanced | Branch target generator | OFF is four-bit two's complement. The target wraps within the 16 instruction addresses. |
| Jump Controller | Advanced | Jump controller | JMP and CALL use ADDR. RET uses RA. SAVE requests a link write only for CALL. Ignore TGT when TAKE is low. |
| Stack Pointer (SP) | Advanced | Stack pointer (SP) | LOAD takes priority. Simultaneous push and pop hold SP. The four-bit address wraps. Data storage is external. |
| Return Address Register | Advanced | Return address register | RA holds PC + 1 modulo 16. A second call overwrites the link. Save the old link for nested calls. |
| Interrupt Controller | Advanced | Interrupt controller | MASK bits suppress grants, not capture. IE enables delivery. ACK clears the highest granted request unless its IRQ remains high. |
| Exception Controller | Advanced | Exception controller | Further faults wait while VALID is high. ACK allows a new fault on the same edge. Read EPC and CAUSE only with VALID. |
| Interrupt Vector Table | Advanced | Interrupt vector table | IDs 0..3 map to addresses 12..15. The starter ROM puts HALT at each reserved entry. |

### 7.5. Instruction pipeline

| Component | Tab | Catalog entry | Behavior and limits |
| --- | --- | --- | --- |
| Pipeline Register | Advanced | Pipeline register | FLUSH clears V even during STALL. STALL otherwise holds the stage. Invalid slots show a zero byte. |
| Pipeline Controller | Advanced | Pipeline controller | PCEN advances fetch. ID and EX each have hold and kill signals for a pipeline register. |
| Hazard Detection Unit | Advanced | Hazard detection unit | An older valid load to RD conflicts with a used RA or RB. Register zero is writable in this model. |
| Forwarding Unit | Advanced | Forwarding unit | For one source RS, SEL 0 reads the file, 1 forwards EX and 2 forwards WB. Replicate per source. |
| Stall Controller | Advanced | Stall controller | A redirect releases both holds. A load hazard lets the older stage drain while decode waits. |
| Flush Controller | Advanced | Flush controller | REDIR kills both stages. A hazard without WAIT inserts an invalid execute slot. WAIT preserves a blocked instruction. |
| Branch Predictor | Advanced | Branch predictor | One shared predictor. TRAIN moves the state toward 3 if TAKEN and toward 0 otherwise. States 2 and 3 predict taken. |
| Branch Target Buffer (BTB) | Advanced | Branch target buffer (BTB) | Two direct-mapped lines. WE stores D under WP. PC0 picks a line and PC3..PC1 must match its tag. Misses read zero. |
| Instruction Scheduler | Advanced | Instruction scheduler | V qualifies READY. OLD1 favors slot 1 on a tie. BUSY suppresses both one-hot grants. |
| Reservation Station | Advanced | Reservation station | One operand slot accepts D with RDY or a pending TAG. SEND broadcasts BUS with ID. ISSUE consumes only a ready slot. PUSH can refill it. |
| Reorder Buffer (ROB) | Advanced | Reorder buffer (ROB) | Two slots. PUSH reserves NEXT. FINISH writes D to a live unfinished TAG. POP needs READY. FLUSH drops both slots. Discard old completions after flush. |
| Register Renaming Unit | Advanced | Register renaming unit | RENAME assigns TAG to RD. RS looks up its mapping. COMMIT releases only the current matching RD and TAG. RENAME wins a tie. |
| Instruction Retirement Unit | Advanced | Instruction retirement unit | VALID and READY with no WAIT grant the head. A fault requests TRAP and FLUSH instead of POP. WE qualifies a successful write. |
