"""Generate the 8-bit processor as ordinary gates and existing catalog parts.

The program and control ROMs are wired by the native assembler. The CPU sees only I and U.
A word is OP[3:0] + ARG[7:0]. U carries an extension's OUT flag, function and constant.
All Python tap lists are ordered from the least significant bit upward.
"""
from instructions import mask, timing


def pair(c, name):
    lo, write_lo = c.state(name)
    hi, write_hi = c.state(name)

    def write(bits, enable, clk, clr):
        write_lo(*bits[:4], enable, clk, clr)
        write_hi(*bits[4:], enable, clk, clr)

    return lo + hi, write


def increment(c, pc):
    lo = c.chip("pc incrementer", *pc[:4])
    hi = c.chip("pc incrementer", *pc[4:])
    return lo[:4] + c.select(pc[4:], hi[:4], lo[4])


def next_pc(c, seq, target, take):
    return [bit for half in (0, 4) for bit in
            c.chip("next pc selector", *seq[half:half+4], *target[half:half+4], take)]


def data_ram(c, addr, data, we, clk, clr):
    banks = c.chip("decoder 2 to 4", *addr[2:4])
    rows = []
    for select in banks:
        write = c.both(we, select)
        rows.append([bit for half in (0, 4) for bit in
                     c.chip("ram 4x4", *addr[:2], *data[half:half+4], write, clk, clr)])
    return [c.either(*(c.both(row[i], sel) for row, sel in zip(rows, banks))) for i in range(8)]


def execute_alu(c, a, literal, function):
    # F=1..7 selects SET, ADD, SUB, AND, XOR, OR or rotate left. OUT is orthogonal.
    f = c.chip("opcode decoder", *function, c.rails()[0])
    pairs = [tap for x, y in zip(a, literal) for tap in (x, c.xor(y, f[3]))]
    total = c.chip("adder 8", f[3], *pairs)[:8]
    arithmetic = c.either(f[2], f[3])
    return [c.either(c.both(f[1], y), c.both(arithmetic, total[i]), c.both(f[4], x, y),
                     c.both(f[5], c.xor(x, y)), c.both(f[6], c.either(x, y)),
                     c.both(f[7], a[i-1])) for i, (x, y) in enumerate(zip(a, literal))]


def build_cpu8(Circuit):
    c = Circuit()
    ins, control = c.word("I", 12), c.word("U", 12)
    irqs = c.word("IRQ")
    ie, wait = c.inp("IE"), c.inp("WAIT")
    clk, clr = timing(c)
    low, high = c.rails()
    pc, write_pc = pair(c, "program counter")
    acc, write_a = c.state("instruction register")
    (in_service, idle), write_mode = c.state()
    saved_a, save_a = c.state("instruction register")
    saved_pc, save_pc = c.state("instruction register")

    # Two banks of pipeline registers hold address, operand, both high nibbles and U's constant.
    # Allocate all outputs first because the execute stage feeds back into decode and fetch.
    def bank():
        stages = [c.state("pipeline register") for _ in range(4)]
        return [taps for taps, _ in stages], [write for _, write in stages]

    dec, write_dec = bank()
    exe, write_exe = bank()
    operand_stage, write_operand = c.state("pipeline register")
    a = operand_stage[:8]
    iv, ev = dec[0][8], exe[0][8]
    epc, arg, fields, constant = [q[:8] for q in exe]
    op, micro = fields[:4], fields[4:]
    line = c.chip("opcode decoder", *op)
    # The shared instruction decoder receives the same upper opcode as the 4-bit system.
    decoded = c.chip("instruction decoder", *arg[:4], *op)
    is_stop = c.both(ev, decoded[-1])

    irq, update_irq = c.state("interrupt controller")
    take_irq = c.both(irq[6], c.inv(wait))
    update_irq(*irqs, *c.const(0), c.both(ie, idle), take_irq, clk, clr)
    vector = c.chip("interrupt vector table", *irq[4:6]) + c.const(15)
    # Interrupt before EX commits. Retry the oldest uncommitted instruction, even in a bubble.
    retry = c.select(c.select(pc, dec[0][:8], iv), epc, ev)
    save_pc(*retry, take_irq, clk, clr)
    save_a(*acc, take_irq, clk, clr)
    halt = c.both(is_stop, c.inv(take_irq))
    blocked = c.either(wait, halt)
    stalled = c.either(blocked, take_irq)
    run, wa, read, store, emit, branch, jump, call, ret, _ = c.chip("control unit", *op, ev, stalled)
    iret = c.both(run, line[14], in_service)
    write_mode(c.either(take_irq, c.both(in_service, c.inv(iret))), clk, clr)

    # Bank the one-level call link so that a handler can call a subroutine independently.
    links = []
    for active in (idle, in_service):
        save = c.both(call, active)
        lo = c.chip("return address register", *epc[:4], save, clk, clr)
        hi = c.register(increment(c, epc)[4:], save, clk, clr)
        links.append(lo + hi)
    link = c.select(*links, in_service)
    jumps = [bit for start in (0, 4) for bit in
             c.chip("jump controller", *op, *arg[start:start+4], *link[start:start+4])[:4]]
    taken = c.chip("branch controller", *op, c.inv(c.either(*a)), branch)[0]
    redirect = c.either(taken, jump, take_irq, iret)
    target = c.select(c.select(c.select(jumps, arg, taken), saved_pc, iret), vector, take_irq)

    extension = c.both(line[0], c.inv(c.either(*arg[4:])), c.either(*arg[:4]), c.either(*micro[:3]))
    literal = c.select(arg, constant, extension)
    func = c.select(op[:3], micro[:3], extension)
    alu = execute_alu(c, a, literal, func)
    ram = data_ram(c, arg, a, store, clk, clr)
    result = c.select(alu, ram, read)
    # Opcode E is IRET here, not the four-bit processor's register ALU mode.
    write = c.either(c.both(wa, c.inv(line[14])), c.both(run, extension))
    write_a(*c.select(result, saved_a, iret), c.either(write, iret), clk, clr)
    publish = c.both(run, extension, micro[3])
    port = c.chip("instruction register", *c.select(a, result, publish), c.either(emit, publish), clk, clr)

    # The single accumulator has tag zero. Decode can bypass ALU results but must wait for RAM.
    id_op = c.chip("opcode decoder", *dec[2][:4])
    reads_a = c.both(iv, c.either(*id_op[2:6], id_op[7], id_op[9], id_op[10], id_op[13],
                                 c.both(id_op[0], c.either(*dec[2][4:7]))))
    tags = [low] * 6
    hazard = c.chip("hazard detection unit", *tags, reads_a, low, line[6], ev)[0]
    bypass = c.chip("forwarding unit", *tags, c.both(write, c.inv(read)), low)[0]
    advance, hold_id, hold_ex, kill_id, kill_ex = c.chip("pipeline controller", blocked, hazard, redirect)
    write_pc(next_pc(c, increment(c, pc), target, redirect), advance, clk, clr)
    for load, bits in zip(write_dec, [pc, ins[:8], ins[8:] + control[8:], control[:8]], strict=True):
        load(*bits, high, hold_id, kill_id, clk, clr)
    for load, word in zip(write_exe, dec, strict=True):
        load(*word, hold_ex, kill_ex, clk, clr)
    write_operand(*c.select(acc, alu, bypass), iv, hold_ex, kill_ex, clk, clr)

    c.show("PC", pc)
    c.show("A", acc)
    c.show("OUT", port)
    for label, value in (("IV", iv), ("EV", ev), ("HAZ", hazard), ("PEND", c.either(*irq[:4])),
                         ("ISR", in_service), ("FLUSH", redirect), ("HALT", halt)):
        c.out(label, value)
    # Internal stage taps are labels, not execution callbacks. The lesson uses them as probes.
    for prefix, stage in (("ID", dec), ("EX", exe)):
        for word, key in zip(stage, ("PC", "ARG", "OP", "DATA")):
            c.nodes[word[0][0]].label = prefix + " " + key
    c.nodes[saved_pc[0][0]].label = "IRQ return"
    c.publish("pipeline cpu 8")
