"""Wire section 7 from the same serializable parts as the rest of the catalog.

The instruction set is local to this teaching CPU. Lists of taps use least significant bit
first. All state changes go through actual registers in the saved circuits.
"""
from __future__ import annotations

INSTRUCTION_SECTIONS = ("Instruction fetch", "Instruction decode", "Instruction control",
                        "Instruction flow", "Instruction pipeline")
FETCH, DECODE, CONTROL, FLOW, PIPELINE = range(7, 12)
# A compound part can introduce a topic before its dependencies in the player and reference.
# Its children still need to be written first so their pin counts are known at build time.
INTRODUCE_FIRST = {
    DECODE: ("instruction decoder",),
    CONTROL: ("control unit",),
    PIPELINE: ("pipeline register", "pipeline controller", "hazard detection unit", "forwarding unit"),
}

# High nibble selects the operation. Low nibble supplies a literal, displacement or field pair.
PROGRAM = (0x15, 0x23, 0x71, 0x32, 0xAE, 0x61, 0xBA, 0xD4, 0xE4, 0xF0, 0x21, 0xC0,
           0xF0, 0xF0, 0xF0, 0xF0)
# Control bits 0..7. Halt has a separate output.
CONTROLS = ("WA", "RD", "WR", "RWE", "BR", "JUMP", "CALL", "RET")
CONTROL_WORDS = (0, 1, 1, 1, 1, 1, 3, 4, 32, 16, 16, 32 | 64, 32 | 128, 8, 1, 0)


def timing(c):
    return c.inp("CLK"), c.inp("CLR")


def same(c, a, b):
    return c.inv(c.either(*(c.xor(x, y) for x, y in zip(a, b, strict=True))))


def mask(c, bits, enable):
    return [c.both(x, enable) for x in bits]


def latch_bit(c, value, enable, clk, clr):
    (q, _), drive = c.state()
    drive(c.mux(q, value, enable), clk, clr)
    return q


def byte_register(c, bits, en, clk, clr):
    return c.register(bits[:4], en, clk, clr) + c.register(bits[4:], en, clk, clr)


def fetch(Circuit):
    c = Circuit()
    data, en = c.word("D"), c.inp("EN")
    c.show("PC", c.register(data, en, *timing(c)))
    c.publish("program counter", FETCH, "Program counter (PC)", "Latch the next address when EN is high.",
              "Four address bits. EN loads D on the next rising edge. CLR returns to address zero.",
              "Program Counter (PC)")

    c = Circuit()
    result = c.add(c.word("PC"), c.const(1))
    c.show("NEXT", result[:4])
    c.out("WRAP", result[4])
    c.publish("pc incrementer", FETCH, "Program counter incrementer", "Add one to the PC. Address 15 wraps to zero.",
              "NEXT = (PC + 1) modulo 16. WRAP is the carry out.", "Program Counter Incrementer")

    c = Circuit()
    seq, tgt = c.word("SEQ"), c.word("TGT")
    c.show("NEXT", c.select(seq, tgt, c.inp("TAKE")))
    c.publish("next pc selector", FETCH, "Next PC selector", "TAKE chooses TGT over sequential address SEQ.",
              component="Next PC Selector")

    c = Circuit()
    c.show("I", c.table(c.word("PC"), PROGRAM, 8))
    c.publish("instruction memory", FETCH, "Instruction memory", "Read the 16-byte teaching program by PC.",
              "Combinational ROM. Bytes in hexadecimal order are 15 23 71 32 AE 61 BA D4 E4 F0 21 C0 F0 F0 F0 F0.",
              "Instruction Memory")

    c = Circuit()
    c.show("I", byte_register(c, c.word("D", 8), c.inp("EN"), *timing(c)))
    c.publish("instruction register", FETCH, "Instruction register (IR)", "Keep the current byte while fetch moves on.",
              "One 8-bit instruction. EN low holds all bits together.", "Instruction Register (IR)")

    c = Circuit()
    target, redirect, en = c.word("TGT"), c.inp("REDIR"), c.inp("EN")
    clk, clr = timing(c)
    pc, update = c.state("program counter")
    seq = c.chip("pc incrementer", *pc)[:4]
    address = c.chip("next pc selector", *seq, *target, redirect)
    update(*address, c.either(en, redirect), clk, clr)
    c.show("PC", pc)
    c.show("I", c.chip("instruction memory", *pc))
    c.publish("instruction fetch unit", FETCH, "Instruction fetch unit (IFU)", "Read the ROM. EN advances. REDIR loads TGT.",
              "The output byte always corresponds to PC. A redirect takes priority over a disabled sequential fetch.",
              "Instruction Fetch Unit (IFU)")

    c = Circuit()
    data = c.word("D", 8)
    push, pop, flush = c.inp("PUSH"), c.inp("POP"), c.inp("FLUSH")
    clk, clr = timing(c)
    (valid, empty), update = c.state()
    ready = c.both(c.inv(flush), c.either(empty, pop))
    accept = c.both(push, ready)
    update(c.both(c.inv(flush), c.either(accept, c.both(valid, c.inv(pop)))), clk, clr)
    c.show("Q", mask(c, c.chip("instruction register", *data, accept, clk, clr), valid))
    c.out("VALID", valid)
    c.out("READY", ready)
    c.publish("instruction buffer", FETCH, "Instruction buffer", "One byte. Pop and replace on the same edge.",
              "PUSH writes only when READY. POP consumes a valid byte. FLUSH empties the buffer on CLK and blocks a simultaneous write.",
              "Instruction Buffer")

    c = Circuit()
    data, push, pop = c.word("D", 8), c.inp("PUSH"), c.inp("POP")
    clk, clr = timing(c)
    lo, hi = [c.chip("fifo", *half, push, pop, clk, clr) for half in (data[:4], data[4:])]
    c.show("Q", lo[:4] + hi[:4])
    c.out("EMPTY", lo[4])
    c.out("FULL", lo[5])
    c.publish("instruction queue", FETCH, "Instruction queue", "Two instructions in arrival order. Pop before push.",
              "Two synchronized nibble FIFOs form a two-byte queue. A simultaneous pop opens space on the same edge.",
              "Instruction Queue")


def decode(Circuit):
    c = Circuit()
    op = c.word("OP")
    low, high = (c.chip("decoder 2 to 4", *half) for half in (op[:2], op[2:]))
    c.show("Y", [c.both(hi, lo) for hi in high for lo in low])
    c.publish("opcode decoder", DECODE, "Opcode decoder", "Raise one of sixteen lines for the high nibble.",
              "Y0 through Y15 are one-hot. Select exactly one line with OP3 through OP0.", "Opcode Decoder")

    c = Circuit()
    op, func = c.word("OP"), c.word("F", 2)
    lines = c.chip("opcode decoder", *op)
    alu = [c.either(lines[3], lines[5]), c.either(lines[4], lines[5])]
    c.show("ALU", c.select(alu, func, lines[14]))
    c.out("ACTIVE", c.either(*lines[2:6], lines[14]))
    c.publish("function decoder", DECODE, "Function decoder", "Choose add, subtract, AND or XOR for the ALU.",
              "Opcodes 2 to 5 imply functions 0 to 3. Opcode E uses F. ACTIVE is low outside these operations.",
              "Function Decoder")

    c = Circuit()
    ins = c.word("I", 8)
    c.show("OP", ins[4:])
    c.show("ARG", ins[:4])
    c.show("R", ins[2:4])
    c.show("F", ins[:2])
    c.publish("instruction field extractor", DECODE, "Instruction field extractor", "Split the byte into opcode and operand fields.",
              "I7..I4 form OP. I3..I0 form ARG. The upper pair of ARG is R and the lower pair is F.",
              "Instruction Field Extractor")

    c = Circuit()
    ins = c.word("I", 8)
    op, arg = ins[4:], ins[:4]
    lines = c.chip("opcode decoder", *op)
    alu = c.chip("function decoder", *op, *arg[:2])
    c.show("OP", op)
    c.show("ARG", arg)
    c.show("ALU", alu[:2])
    c.out("WA", c.either(*lines[1:7], lines[14]))
    c.out("STORE", lines[7])
    c.out("BR", c.either(lines[9], lines[10]))
    c.out("JUMP", c.either(lines[8], lines[11], lines[12]))
    c.out("HALT", lines[15])
    c.publish("instruction decoder", DECODE, "Instruction decoder", "Decode a byte into fields and execution signals.",
              "WA writes the accumulator. STORE writes RAM. BR tests the accumulator. JUMP includes CALL and RET. F halts.",
              "Instruction Decoder")

    c = Circuit()
    ins = c.word("I", 8)
    lines = c.chip("opcode decoder", *ins[4:])
    c.show("LIT", ins[:4])
    c.show("ADDR", ins[:2])
    c.show("R", ins[2:4])
    c.out("IMM", c.either(*lines[1:6]))
    c.out("MEM", c.either(lines[6], lines[7]))
    c.out("REG", c.either(lines[13], lines[14]))
    c.publish("operand decoder", DECODE, "Operand decoder", "Select literal, RAM row or register index.",
              "The fields are always wired through. IMM, MEM and REG identify which data operand is meaningful.",
              "Operand Decoder")

    c = Circuit()
    arg, sign = c.word("ARG"), c.inp("SIGN")
    c.show("IMM", arg + [c.both(sign, arg[3])] * 4)
    c.publish("immediate generator", DECODE, "Immediate generator", "Expand a 4-bit literal into an 8-bit value.",
              "SIGN copies bit 3 into bits 4 through 7. With SIGN low those bits are zero.", "Immediate Generator")

    c = Circuit()
    lines = c.chip("opcode decoder", *c.word("OP"))
    modes = {"NONE": (0, 15), "IMM": (1, 2, 3, 4, 5), "DIRECT": (6, 7), "ABS": (8, 11),
             "REL": (9, 10), "LINK": (12,), "REG": (13, 14)}
    for mode, codes in modes.items():
        c.out(mode, c.either(*(lines[i] for i in codes)))
    c.publish("addressing mode decoder", DECODE, "Addressing mode decoder", "Identify one of seven operand modes.",
              "NONE covers NOP and HALT. ABS uses a target. REL uses a signed offset from PC + 1. LINK reads the return address.",
              "Addressing Mode Decoder")

    c = Circuit()
    c.show("SEL", mask(c, c.chip("decoder 2 to 4", *c.word("R", 2)), c.inp("EN")))
    c.publish("register address decoder", DECODE, "Register address decoder", "Enable exactly one register, or none.",
              "R is the two-bit index. If EN is low every select line is low.", "Register Address Decoder")

def control(Circuit):
    c = Circuit()
    op = c.word("OP")
    c.show("W", c.table(op, CONTROL_WORDS, 8))
    c.out("HALT", c.both(*op))
    c.publish("control signal generator", CONTROL, "Control signal generator", "Convert an opcode into eight control bits.",
              "W0..W7 are WA, RD, WR, RWE, BR, JUMP, CALL and RET. HALT has its own line.",
              "Control Signal Generator")

    c = Circuit()
    op, valid, stall = c.word("OP"), c.inp("VALID"), c.inp("STALL")
    signals = c.chip("control signal generator", *op)
    run = c.both(valid, c.inv(stall), c.inv(signals[8]))
    c.out("PCEN", run)
    for name, bit in zip(CONTROLS, signals[:8], strict=True):
        c.out(name, c.both(run, bit))
    c.out("HALT", c.both(valid, signals[8]))
    c.publish("control unit", CONTROL, "Control unit (CU)", "Block side effects during stalls and invalid slots.",
              "PCEN and the eight enables require VALID, no STALL and an opcode other than F. A valid F asserts HALT.",
              "Control Unit (CU)")

    c = Circuit()
    c.show("Q", byte_register(c, c.word("D", 8), c.inp("EN"), *timing(c)))
    c.publish("control word register", CONTROL, "Control word register", "Store all eight enables on one edge.",
              "Connect W0..W7 to D0..D7. EN low keeps the previous word. CLR removes every enable.",
              "Control Word Register")

    c = Circuit()
    hold = c.inp("HOLD")
    clk, clr = timing(c)
    (dec, _), next_dec = c.state()
    (execute, _), next_exec = c.state()
    read = c.inv(c.either(dec, execute))
    next_dec(c.mux(read, dec, hold), clk, clr)
    next_exec(c.mux(dec, execute, hold), clk, clr)
    c.out("FETCH", read)
    c.out("DECODE", dec)
    c.out("EXEC", execute)
    c.publish("instruction sequencer", CONTROL, "Instruction sequencer", "Step through fetch, decode and execute.",
              "A three-state controller. CLR selects FETCH. HOLD repeats the current phase.", "Instruction Sequencer")

    c = Circuit()
    address = c.word("A", 3)
    c.show("W", c.table(address, [1 << i for i in range(8)], 8))
    c.show("NEXT", c.table(address, [1, 2, 3, 4, 5, 0, 0, 7], 3))
    c.out("TEST", c.both(address[2], c.inv(address[1]), c.inv(address[0])))
    c.publish("microcode rom", CONTROL, "Microcode ROM", "Read a control word and its successor address.",
              "W selects fetch, read, ALU, write, test, increment, redirect or stop. Row 4 tests Z. Row 7 loops.",
              "Microcode ROM")

    c = Circuit()
    word, addr, test = c.word("D", 8), c.word("ADDR", 3), c.inp("TEST")
    en = c.inp("EN")
    clk, clr = timing(c)
    c.show("W", byte_register(c, word, en, clk, clr))
    extra = c.register(addr + [test], en, clk, clr)
    c.show("NEXT", extra[:3])
    c.out("COND", extra[3])
    c.publish("microinstruction register", CONTROL, "Microinstruction register", "Latch a word, successor and condition together.",
              "EN captures twelve bits on one edge. The low eight are control signals, the next three are the address and the last bit enables the test.",
              "Microinstruction Register")

    c = Circuit()
    target, load, en = c.word("D", 3), c.inp("LOAD"), c.inp("EN")
    clk, clr = timing(c)
    q, update = c.state("load register 4")
    inc = c.add(q, c.const(1))[:3]
    update(*c.select(inc, target, load), c.rails()[0], en, clk, clr)
    c.show("U", q[:3])
    c.publish("microprogram counter", CONTROL, "Microprogram counter", "Advance modulo eight or load a microaddress.",
              "EN enables a step. LOAD selects D over U + 1. CLR always returns to row zero.",
              "Microprogram Counter")

    c = Circuit()
    z, en = c.inp("Z"), c.inp("EN")
    clk, clr = timing(c)
    addr, update = c.state("microprogram counter")
    rom = c.chip("microcode rom", *addr)
    dest = c.select(rom[8:11], c.const(6, 3), c.both(z, rom[11]))
    update(*dest, c.rails()[1], en, clk, clr)
    c.show("U", addr)
    c.show("W", rom[:8])
    c.show("NEXT", dest)
    c.publish("microcode sequencer", CONTROL, "Microcode sequencer", "Follow the ROM and branch on Z at row 4.",
              "With EN high the sequence is 0, 1, 2, 3, 4, then 5 or 6 and back to 0. Z selects row 6.",
              "Microcode Sequencer")


def flow(Circuit):
    c = Circuit()
    bits, enables = c.word("D"), c.word("MASK")
    clk, clr = timing(c)
    c.show("Q", [latch_bit(c, d, m, clk, clr) for d, m in zip(bits, enables)])
    c.publish("status register", FLOW, "Status register", "Change only the status bits selected by MASK.",
              "Q0..Q3 represent interrupt enable, mode, error and busy. Each bit has an independent write mask.",
              "Status Register")

    c = Circuit()
    flags = [c.inp(x) for x in ("Z", "N", "C", "V")]
    q = c.register(flags, c.inp("WE"), *timing(c))
    for name, bit in zip(("QZ", "QN", "QC", "QV"), q):
        c.out(name, bit)
    c.publish("flags register", FLOW, "Flags register", "Retain zero, negative, carry and overflow.",
              "WE samples the four flags together. A disabled write preserves the previous comparison.",
              "Flags Register")

    c = Circuit()
    sel = c.word("SEL", 3)
    z, n, carry, v = [c.inp(x) for x in ("Z", "N", "C", "V")]
    choices = [c.rails()[1], z, c.inv(z), carry, c.inv(carry), n, v, c.xor(n, v)]
    for s in sel:
        choices = [c.mux(a, b, s) for a, b in zip(choices[::2], choices[1::2])]
    c.out("PASS", choices[0])
    c.publish("condition evaluator", FLOW, "Condition evaluator", "Test flags with a three-bit condition code.",
              "SEL 0..7 chooses always, Z, not Z, C, not C, N, V or signed less than (N XOR V).",
              "Condition Evaluator")

    c = Circuit()
    op, z, valid = c.word("OP"), c.inp("Z"), c.inp("VALID")
    lines = c.chip("opcode decoder", *op)
    c.out("TAKEN", c.both(valid, c.either(c.both(lines[9], z), c.both(lines[10], c.inv(z)))))
    c.out("BR", c.both(valid, c.either(lines[9], lines[10])))
    c.publish("branch controller", FLOW, "Branch controller", "Opcode 9 branches on zero. A branches on nonzero.",
              "VALID qualifies both BR and TAKEN. BR identifies a conditional instruction even if its condition fails.",
              "Branch Controller")

    c = Circuit()
    pc, off = c.word("PC"), c.word("OFF")
    seq = c.chip("pc incrementer", *pc)[:4]
    c.show("TGT", c.add(seq, off)[:4])
    c.publish("branch target generator", FLOW, "Branch target generator", "Add a signed displacement to PC + 1.",
              "OFF is four-bit two's complement. The target wraps within the 16 instruction addresses.",
              "Branch Target Generator")

    c = Circuit()
    op, addr, ra = c.word("OP"), c.word("ADDR"), c.word("RA")
    lines = c.chip("opcode decoder", *op)
    c.show("TGT", c.select(addr, ra, lines[12]))
    c.out("TAKE", c.either(lines[8], lines[11], lines[12]))
    c.out("SAVE", lines[11])
    c.publish("jump controller", FLOW, "Jump controller", "Route JMP, CALL and RET to the right target.",
              "JMP and CALL use ADDR. RET uses RA. SAVE requests a link write only for CALL. Ignore TGT when TAKE is low.",
              "Jump Controller")

    c = Circuit()
    start, load, push, pop = c.word("D"), c.inp("LOAD"), c.inp("PUSH"), c.inp("POP")
    clk, clr = timing(c)
    q, update = c.state("load register 4")
    step = c.add(q, c.const(1), push)[:4]
    update(*c.select(step, start, load), c.either(load, c.xor(push, pop)), clk, clr)
    c.show("SP", q)
    c.publish("stack pointer", FLOW, "Stack pointer (SP)", "Push decrements and pop increments the pointer.",
              "LOAD takes priority. Simultaneous push and pop hold SP. The four-bit address wraps. Data storage is external.",
              "Stack Pointer (SP)")

    c = Circuit()
    pc, call = c.word("PC"), c.inp("CALL")
    c.show("RA", c.register(c.chip("pc incrementer", *pc)[:4], call, *timing(c)))
    c.publish("return address register", FLOW, "Return address register", "On CALL remember the following instruction.",
              "RA holds PC + 1 modulo 16. A second call overwrites the link. Save the old link for nested calls.",
              "Return Address Register")

    c = Circuit()
    irq, disable = c.word("IRQ"), c.word("MASK")
    ie, ack = c.inp("IE"), c.inp("ACK")
    clk, clr = timing(c)
    pending, update = c.state("register 4")
    enabled = [c.both(p, c.inv(m), ie) for p, m in zip(pending, disable)]
    grant = [c.both(bit, *(c.inv(y) for y in enabled[i+1:])) for i, bit in enumerate(enabled)]
    keep = [c.either(incoming, c.both(p, c.inv(c.both(g, ack))))
            for incoming, p, g in zip(irq, pending, grant)]
    update(*keep, clk, clr)
    c.show("P", pending)
    c.show("ID", [c.either(grant[1], grant[3]), c.either(grant[2], grant[3])])
    c.out("VALID", c.either(*grant))
    c.publish("interrupt controller", FLOW, "Interrupt controller", "Remember four requests. Service IRQ3 first.",
              "MASK bits suppress grants, not capture. IE enables delivery. ACK clears the highest granted request unless its IRQ remains high.",
              "Interrupt Controller")

    c = Circuit()
    pc, code = c.word("PC"), c.word("CODE", 2)
    fault, ack = c.inp("FAULT"), c.inp("ACK")
    clk, clr = timing(c)
    (busy, idle), update = c.state()
    take = c.both(fault, c.either(idle, ack))
    update(c.either(take, c.both(busy, c.inv(ack))), clk, clr)
    c.show("EPC", c.register(pc, take, clk, clr))
    c.show("CAUSE", c.register(code + c.const(0, 2), take, clk, clr)[:2])
    c.out("VALID", busy)
    c.publish("exception controller", FLOW, "Exception controller", "Latch the first fault address and cause until ACK.",
              "Further faults wait while VALID is high. ACK allows a new fault on the same edge. Read EPC and CAUSE only with VALID.",
              "Exception Controller")

    c = Circuit()
    c.show("ADDR", c.table(c.word("ID", 2), (12, 13, 14, 15), 4))
    c.publish("interrupt vector table", FLOW, "Interrupt vector table", "Map interrupt IDs to four reserved ROM addresses.",
              "IDs 0..3 map to addresses 12..15. The starter ROM puts HALT at each reserved entry.",
              "Interrupt Vector Table")

def pipeline(Circuit):
    c = Circuit()
    data = c.word("D", 8)
    valid, stall, flush = c.inp("VALID"), c.inp("STALL"), c.inp("FLUSH")
    clk, clr = timing(c)
    (v, _), update = c.state()
    update(c.both(c.inv(flush), c.mux(valid, v, stall)), clk, clr)
    stored = byte_register(c, data, c.inv(stall), clk, clr)
    c.show("Q", mask(c, stored, v))
    c.out("V", v)
    c.publish("pipeline register", PIPELINE, "Pipeline register", "Move a byte and its valid bit between stages.",
              "FLUSH clears V even during STALL. STALL otherwise holds the stage. Invalid slots show a zero byte.",
              "Pipeline Register")

    c = Circuit()
    wait, hazard, redirect = c.inp("WAIT"), c.inp("HAZ"), c.inp("REDIR")
    c.out("IDHOLD", c.both(c.inv(redirect), c.either(wait, hazard)))
    c.out("EXHOLD", c.both(c.inv(redirect), wait))
    c.publish("stall controller", PIPELINE, "Stall controller", "Hold both stages for WAIT or only ID for a hazard.",
              "A redirect releases both holds. A load hazard lets the older stage drain while decode waits.",
              "Stall Controller")

    c = Circuit()
    wait, hazard, redirect = c.inp("WAIT"), c.inp("HAZ"), c.inp("REDIR")
    c.out("KILLID", redirect)
    c.out("KILLEX", c.either(redirect, c.both(hazard, c.inv(wait))))
    c.publish("flush controller", PIPELINE, "Flush controller", "Invalidate wrong-path work or insert a bubble.",
              "REDIR kills both stages. A hazard without WAIT inserts an invalid execute slot. WAIT preserves a blocked instruction.",
              "Flush Controller")

    c = Circuit()
    args = [c.inp(k) for k in ("WAIT", "HAZ", "REDIR")]
    holds = c.chip("stall controller", *args)
    kills = c.chip("flush controller", *args)
    c.out("PCEN", c.inv(holds[0]))
    for name, bit in zip(("IDHOLD", "EXHOLD", "KILLID", "KILLEX"), holds + kills):
        c.out(name, bit)
    c.publish("pipeline controller", PIPELINE, "Pipeline controller", "Prioritize redirect over wait over data hazard.",
              "PCEN advances fetch. ID and EX each have hold and kill signals for a pipeline register.",
              "Pipeline Controller")

    c = Circuit()
    ra, rb, rd = [c.word(k, 2) for k in ("RA", "RB", "RD")]
    usea, useb, load, valid = [c.inp(k) for k in ("USEA", "USEB", "LOAD", "VALID")]
    hit_a = c.both(usea, same(c, ra, rd))
    hit_b = c.both(useb, same(c, rb, rd))
    c.out("HAZ", c.both(load, valid, c.either(hit_a, hit_b)))
    c.publish("hazard detection unit", PIPELINE, "Hazard detection unit", "Detect a load followed by a dependent read.",
              "An older valid load to RD conflicts with a used RA or RB. Register zero is writable in this model.",
              "Hazard Detection Unit")

    c = Circuit()
    rs, ex, wb = [c.word(k, 2) for k in ("RS", "EX", "WB")]
    from_ex = c.both(c.inp("EXWE"), same(c, rs, ex))
    from_wb = c.both(c.inp("WBWE"), same(c, rs, wb), c.inv(from_ex))
    c.show("SEL", [from_ex, from_wb])
    c.publish("forwarding unit", PIPELINE, "Forwarding unit", "Prefer the most recent matching producer.",
              "For one source RS, SEL 0 reads the file, 1 forwards EX and 2 forwards WB. Replicate per source.",
              "Forwarding Unit")

    c = Circuit()
    train, taken = c.inp("TRAIN"), c.inp("TAKEN")
    clk, clr = timing(c)
    q, update = c.state("load register 4")
    step = c.table(q[:2] + [taken], [0, 0, 1, 2, 1, 2, 3, 3], 2)
    update(*step, *c.const(0, 2), train, clk, clr)
    c.show("STATE", q[:2])
    c.out("PRED", q[1])
    c.publish("branch predictor", PIPELINE, "Branch predictor", "Train a two-bit saturating direction counter.",
              "One shared predictor. TRAIN moves the state toward 3 if TAKEN and toward 0 otherwise. States 2 and 3 predict taken.",
              "Branch Predictor")

    c = Circuit()
    pc, wp, target = [c.word(k) for k in ("PC", "WP", "D")]
    we = c.inp("WE")
    clk, clr = timing(c)
    rows = []
    for index in (c.inv(wp[0]), wp[0]):
        enable = c.both(we, index)
        tag = c.register(wp[1:] + [c.rails()[1]], enable, clk, clr)
        rows.append(tag + c.register(target, enable, clk, clr))
    row = c.select(*rows, pc[0])
    hit = c.both(row[3], same(c, row[:3], pc[1:]))
    c.show("TGT", mask(c, row[4:], hit))
    c.out("HIT", hit)
    c.publish("branch target buffer", PIPELINE, "Branch target buffer (BTB)", "Look up a saved target by branch PC and tag.",
              "Two direct-mapped lines. WE stores D under WP. PC0 picks a line and PC3..PC1 must match its tag. Misses read zero.",
              "Branch Target Buffer (BTB)")

    c = Circuit()
    v, r, old1, busy = c.word("V", 2), c.word("READY", 2), c.inp("OLD1"), c.inp("BUSY")
    a, b = (c.both(x, y, c.inv(busy)) for x, y in zip(v, r))
    c.show("ISSUE", [c.both(a, c.either(c.inv(b), c.inv(old1))), c.both(b, c.either(c.inv(a), old1))])
    c.publish("instruction scheduler", PIPELINE, "Instruction scheduler", "Issue the oldest ready slot to a free unit.",
              "V qualifies READY. OLD1 favors slot 1 on a tie. BUSY suppresses both one-hot grants.",
              "Instruction Scheduler")

    c = Circuit()
    d, tag, ready = c.word("D"), c.word("TAG", 2), c.inp("RDY")
    data, match_tag = c.word("BUS"), c.word("ID", 2)
    send, push, issue = c.inp("SEND"), c.inp("PUSH"), c.inp("ISSUE")
    clk, clr = timing(c)
    (valid, empty), set_valid = c.state()
    (awake, asleep), set_ready = c.state()
    tags, write_tag = c.state("load register 4")
    consume = c.both(issue, valid, awake)
    accept = c.both(push, c.either(empty, consume))
    # Match a simultaneous broadcast against the incoming tag on allocation.
    match = c.both(send, same(c, match_tag, c.select(tags[:2], tag, accept)))
    wake = c.both(match, c.mux(c.both(valid, asleep), c.inv(ready), accept))
    set_valid(c.either(accept, c.both(valid, c.inv(consume))), clk, clr)
    set_ready(c.either(wake, c.both(accept, ready), c.both(awake, c.inv(consume))), clk, clr)
    write_tag(*tag, *c.const(0, 2), accept, clk, clr)
    value = c.register(c.select(d, data, wake), c.either(wake, c.both(accept, ready)), clk, clr)
    c.out("FULL", valid)
    c.out("READY", c.both(valid, awake))
    c.show("Q", mask(c, value, c.both(valid, awake)))
    c.publish("reservation station", PIPELINE, "Reservation station", "Wait for a tagged operand before issue.",
              "One operand slot accepts D with RDY or a pending TAG. SEND broadcasts BUS with ID. ISSUE consumes only a ready slot. PUSH can refill it.",
              "Reservation Station")

    c = Circuit()
    data = c.word("D")
    push, finish, tag, pop, flush = [c.inp(k) for k in ("PUSH", "FINISH", "TAG", "POP", "FLUSH")]
    clk, clr = timing(c)
    (head, _), set_head = c.state()
    (tail, _), set_tail = c.state()
    valid, done, values = [], [], []
    set_valid, set_done = [], []
    for _ in range(2):
        (v, _), load_valid = c.state()
        (d, _), load_done = c.state()
        valid.append(v)
        done.append(d)
        set_valid.append(load_valid)
        set_done.append(load_done)
    full = c.both(*valid)
    front = c.mux(*valid, head)
    ready = c.both(front, c.mux(*done, head))
    remove = c.both(pop, ready)
    allocate = c.both(push, c.either(c.inv(full), remove))
    run = c.inv(flush)
    set_head(c.both(run, c.xor(head, remove)), clk, clr)
    set_tail(c.both(run, c.xor(tail, allocate)), clk, clr)
    for i in range(2):
        alloc = c.both(allocate, tail if i else c.inv(tail))
        retire = c.both(remove, head if i else c.inv(head))
        fill = c.both(finish, tag if i else c.inv(tag), valid[i], c.inv(done[i]), run)
        set_valid[i](c.both(run, c.either(alloc, c.both(valid[i], c.inv(retire)))), clk, clr)
        set_done[i](c.both(run, c.inv(alloc), c.inv(retire), c.either(done[i], fill)), clk, clr)
        values.append(c.register(data, fill, clk, clr))
    c.show("Q", mask(c, c.select(*values, head), ready))
    c.out("HEAD", head)
    c.out("NEXT", tail)
    c.out("FULL", full)
    c.out("VALID", front)
    c.out("READY", ready)
    c.publish("reorder buffer", PIPELINE, "Reorder buffer (ROB)", "Complete by tag, retire only the oldest result.",
              "Two slots. PUSH reserves NEXT. FINISH writes D to a live unfinished TAG. POP needs READY. FLUSH drops both slots. Discard old completions after flush.",
              "Reorder Buffer (ROB)")

    c = Circuit()
    rs, rd, tag = [c.word(k, 2) for k in ("RS", "RD", "TAG")]
    rename, commit = c.inp("RENAME"), c.inp("COMMIT")
    clk, clr = timing(c)
    file, update = c.state("register file")
    hit = c.both(file[6], same(c, file[4:6], tag))
    enable = c.either(rename, c.both(commit, hit))
    update(*rs, *rd, *rd, *tag, rename, c.rails()[0], enable, clk, clr)
    c.show("MAP", mask(c, file[:2], file[2]))
    c.out("VALID", file[2])
    c.publish("register renaming unit", PIPELINE, "Register renaming unit", "Map four register names to pending result tags.",
              "RENAME assigns TAG to RD. RS looks up its mapping. COMMIT releases only the current matching RD and TAG. RENAME wins a tie.",
              "Register Renaming Unit")

    c = Circuit()
    valid, ready, fault, wait, we = [c.inp(k) for k in ("VALID", "READY", "FAULT", "WAIT", "WE")]
    granted = c.both(valid, ready, c.inv(wait))
    commit = c.both(granted, c.inv(fault))
    trap = c.both(granted, fault)
    c.out("COMMIT", commit)
    c.out("POP", commit)
    c.out("WRITE", c.both(commit, we))
    c.out("TRAP", trap)
    c.out("FLUSH", trap)
    c.publish("instruction retirement unit", PIPELINE, "Instruction retirement unit", "Commit a ready head or trap on its fault.",
              "VALID and READY with no WAIT grant the head. A fault requests TRAP and FLUSH instead of POP. WE qualifies a successful write.",
              "Instruction Retirement Unit")

def systems(Circuit):
    # The ROM and an external byte share the same decoder and the same state changes.
    c = Circuit()
    external, manual = c.word("D", 8), c.inp("EXT")
    clk, clr = timing(c)
    low, high = c.rails()
    pc, set_pc = c.state("program counter")
    acc, set_acc = c.state("load register 4")
    rom = c.chip("instruction memory", *pc)
    ins = c.select(rom, external, manual)
    decoded = c.chip("instruction decoder", *ins)
    op, arg, func = decoded[:4], decoded[4:8], decoded[8:10]
    control = c.chip("control unit", *op, high, low)
    advance, wa, rd, wr, rwe, branch, jump, call, _, halt = control
    # The architectural accumulator is separate from the four scratch registers.
    registers = c.chip("register file", *arg[2:], *arg[2:], *arg[2:], *acc, rwe, clk, clr)
    memory = c.chip("ram 4x4", *arg[:2], *acc, wr, clk, clr)
    operand = c.chip("operand decoder", *ins)
    source = c.select(arg, registers[:4], operand[-1])
    result = c.chip("alu", *acc, *source, *func)
    literal = c.both(op[0], c.inv(c.either(*op[1:])))
    data = c.select(c.select(result[:4], arg, literal), memory, rd)
    set_acc(*data, wa, clk, clr)

    # Relative branches start at the following address. CALL saves that same address.
    zero = c.inv(c.either(*acc))
    link = c.chip("return address register", *pc, call, clk, clr)
    jumps = c.chip("jump controller", *op, *arg, *link)
    taken = c.chip("branch controller", *op, zero, branch)[0]
    relative = c.chip("branch target generator", *pc, *arg)
    target = c.select(jumps[:4], relative, taken)
    redirect = c.either(taken, jump)
    seq = c.chip("pc incrementer", *pc)
    nxt = c.chip("next pc selector", *seq[:4], *target, redirect)
    set_pc(*nxt, advance, clk, clr)
    c.show("PC", pc)
    c.show("A", acc)
    c.show("OP", op)
    c.show("ARG", arg)
    c.out("TAKE", redirect)
    c.out("HALT", halt)
    c.publish("teaching cpu", CONTROL, "4-bit teaching CPU", "Pulse CLK to run one byte. EXT selects D over ROM.",
              component=False, group="SYSTEM")

    # This second lab isolates movement and validity. No architectural writes occur.
    c = Circuit()
    target = c.word("TGT")
    wait, hazard, redirect = c.inp("WAIT"), c.inp("HAZ"), c.inp("REDIR")
    clk, clr = timing(c)
    pcen, hold_id, hold_ex, kill_id, kill_ex = c.chip("pipeline controller", wait, hazard, redirect)
    fetch = c.chip("instruction fetch unit", *target, redirect, pcen, clk, clr)
    decode = c.chip("pipeline register", *fetch[4:], c.rails()[1], hold_id, kill_id, clk, clr)
    execute = c.chip("pipeline register", *decode, hold_ex, kill_ex, clk, clr)
    c.show("PC", fetch[:4])
    c.show("ID", decode[4:8])
    c.out("IV", decode[8])
    c.show("EX", execute[4:8])
    c.out("EV", execute[8])
    c.publish("pipeline lab", PIPELINE, "Two-stage pipeline", "Track opcodes through decode and execute.",
              component=False, group="SYSTEM")


def build_instructions(Circuit):
    fetch(Circuit)
    decode(Circuit)
    control(Circuit)
    flow(Circuit)
    pipeline(Circuit)
    systems(Circuit)
