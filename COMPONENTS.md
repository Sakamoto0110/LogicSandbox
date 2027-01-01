# LogicSandbox component reference

The six sections cover **89 component families**. Open the catalog with **C**, choose the indicated tab, type the part name and click the canvas to place a copy. Double-click a chip to inspect the circuit. Choose **Try** for a wired experiment, or **Shift+Enter** on a selected gate or chip. Additional widths and instruments are available.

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
