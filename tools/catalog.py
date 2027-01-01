"""Build inspectable catalog chips from the project's own gates and smaller chips.

Run with Python 3.10+ from any directory. The player only needs the generated files.
This script touches its own published files under starter/chips, the catalog include
and COMPONENTS.md. It never reads the player's saves or templates.
"""
from __future__ import annotations

from collections import defaultdict
from copy import deepcopy
from dataclasses import dataclass, field
from functools import lru_cache
import hashlib
import json
from pathlib import Path
from instructions import build_instructions, INSTRUCTION_SECTIONS, INTRODUCE_FIRST
from cpu8 import build_cpu8


ROOT = Path(__file__).resolve().parents[1]
CHIPS = ROOT / "starter" / "chips"
SECTIONS = ("Fundamental logic", "Combinational logic", "Sequential logic",
            "Memory and storage", "Buses and routing", "Functional units", *INSTRUCTION_SECTIONS)
GROUPS = ("GATE", "LOGIC", "STATE", "MEMORY", "BUS", "UNIT", "FETCH", "DECODE", "CONTROL", "FLOW", "PIPELINE")
entries = []
components = defaultdict(list)


def level(section, title):
    if section >= 6 or (section == 4 and title not in ("SRAM", "RAM · 4 × 4 bits", "ROM · 4 × 4 bits")):
        return "Advanced"
    if title in {"Register file", "LFSR", "Synchronizer", "Finite state machine (FSM)", "Bus arbiter",
                 "Bus transceiver", "Crossbar switch", "Divider", "Leading zero counter", "Trailing zero counter"}:
        return "Advanced"
    return "Intermediate"


def describe(section, component, title, notes, page=None):
    page = page or level(section, title)
    components[section].append((component, page, title, notes))


def document(name):
    return json.loads((CHIPS / (name + ".json")).read_text(encoding="utf-8"))


def samples():
    # Keep serialization, artwork and sprite settings identical to hand-built pieces.
    kinds = {}
    for name in ("mux 2", "half adder", "jk flip-flop", "compare 1"):
        for e in document(name)["entities"]:
            p = e["components"].get("Piece")
            kinds.setdefault(p["kind"] if p else "Wire", e)
    return kinds


SAMPLES = samples()
Tap = tuple[int, int]


@dataclass
class Node:
    kind: str
    name: str
    inputs: int
    outputs: int
    column: int
    links: dict[int, Tap] = field(default_factory=dict)
    x: int = 0
    y: int = 0
    order: int = -1
    label: str = ""

    def size(self):
        if self.kind == "Chip":
            return max(208, 64 + 9 * len(self.name)), 64 + 24 * max(self.inputs, self.outputs)
        if self.kind in ("Pack", "Unpack"):
            return 48, 176
        return 72, 72


@lru_cache(None)
def pins(name):
    meta = document(name)["meta"]
    return meta["inputs"], meta["outputs"]


class Circuit:
    def __init__(self):
        self.nodes = []
        self.ports = {"In": [], "Out": []}
        self.memo = {}
        self.constants = None
        self.uses = set()

    def node(self, kind, name, n, m, args=(), column=None):
        if column is None:
            column = 1 + max((self.nodes[i].column for i, _ in args), default=0)
        i = len(self.nodes)
        p = Node(kind, name, n, m, column, dict(enumerate(args)))
        self.nodes.append(p)
        if kind in self.ports:
            p.order = len(self.ports[kind])
            self.ports[kind].append(i)
        return [(i, j) for j in range(m)]

    def inp(self, name):
        return self.node("In", name, 1, 1, column=0)[0]

    def word(self, name, width=4):
        return [self.inp(name + str(i)) for i in range(width)]

    def out(self, name, tap):
        self.node("Out", name, 1, 1, [tap])

    def show(self, name, bits):
        for i, bit in enumerate(bits):
            self.out(name + str(i), bit)

    def chip(self, name, *args):
        n, m = pins(name)
        assert len(args) == n, (name, n, len(args))
        self.uses.add(name)
        return self.node("Chip", name, n, m, args)

    def state(self, name="dff"):
        """Allocate the Q pins before wiring the next-state feedback."""
        n, m = pins(name)
        self.uses.add(name)
        outputs = self.node("Chip", name, n, m, column=2)
        p = self.nodes[outputs[0][0]]

        def connect(*args):
            assert len(args) == n and not p.links
            p.links.update(enumerate(args))

        return outputs, connect

    def gate(self, kind, *args):
        key = kind, args
        if key not in self.memo:
            self.memo[key] = self.node(kind, "", len(args), 1, args)[0]
        return self.memo[key]

    def rails(self):
        if self.constants is None:
            # In this simulator an unconnected gate input reads low.
            high = self.node("Not", "", 1, 1)[0]
            self.constants = (self.inv(high), high)
        return self.constants

    def const(self, value, width=4):
        return [self.rails()[(value >> i) & 1] for i in range(width)]

    def inv(self, a):
        return self.gate("Not", a)

    def combine(self, kind, *args):
        if len(args) == 1:
            return args[0]
        if len(args) == 2:
            return self.gate(kind, *args)
        middle = len(args) // 2
        return self.gate(kind, self.combine(kind, *args[:middle]), self.combine(kind, *args[middle:]))

    def both(self, *args):
        return self.combine("And", *args)

    def either(self, *args):
        return self.combine("Or", *args)

    def xor(self, *args):
        return self.combine("Xor", *args)

    def mux(self, a, b, select):
        if a == b:
            return a
        key = "mux", a, b, select
        if key not in self.memo:
            self.memo[key] = self.chip("mux 2", a, b, select)[0]
        return self.memo[key]

    def select(self, a, b, select):
        return [self.mux(x, y, select) for x, y in zip(a, b, strict=True)]

    def add(self, a, b, sub=None):
        assert len(a) == len(b) == 4
        pairs = [bit for pair in zip(a, b) for bit in pair]
        return self.chip("add sub 4", sub, *pairs) if sub is not None else self.chip("adder 4", self.rails()[0], *pairs)

    def register(self, data, load, clock, clear):
        return self.chip("load register 4", *data, load, clock, clear)

    def flop(self, data, clock, clear):
        return self.chip("dff", data, clock, clear)[0]

    def table(self, args, values, width):
        """A shared, reduced binary selection tree. No runtime arithmetic callback."""
        assert len(values) == 1 << len(args)
        low, high = self.rails()

        @lru_cache(None)
        def tree(level, column):
            if all(bit == column[0] for bit in column):
                return high if column[0] else low
            midpoint = len(column) // 2
            a, b = tree(level - 1, column[:midpoint]), tree(level - 1, column[midpoint:])
            if (a, b) == (low, high):
                return args[level]
            if (a, b) == (high, low):
                return self.inv(args[level])
            return self.mux(a, b, args[level])

        return [tree(len(args) - 1, tuple((value >> i) & 1 for value in values)) for i in range(width)]

    def layout(self):
        last = max(p.column for p in self.nodes if p.kind != "Out") + 1
        columns = defaultdict(list)
        for p in self.nodes:
            if p.kind == "Out":
                p.column = last
            columns[p.column].append(p)
        for col, nodes in columns.items():
            y = -sum(p.size()[1] + 64 for p in nodes) // 2
            for p in nodes:
                pitch = p.size()[1] + 64
                p.x, p.y = (2 * col - last) * 216, y + pitch // 2
                y += pitch

    def publish(self, name, section=None, title="", detail="", notes="", component=None, page=None, group=None):
        self.layout()
        items = []
        ids = set()

        def new(kind, label):
            item = deepcopy(SAMPLES[kind])
            uid = hashlib.sha256(f"LogicSandbox/{name}/{len(items)}".encode()).hexdigest()[:16]
            assert uid not in ids
            ids.add(uid)
            item.update(id=uid, name=label)
            items.append(item)
            return item["components"]

        for p in self.nodes:
            base = p.kind if p.kind not in ("Pack", "Unpack") else "In"
            data = new(base, p.name if p.kind == "Chip" else
                       {"Pack": "bus pack", "Unpack": "bus unpack"}.get(p.kind, SAMPLES[base]["name"]))
            data["Transform2D"]["position"] = [p.x, p.y]
            values = data["Piece"]
            values.update(kind=p.kind, label=p.label or p.name, inputs=p.inputs, outputs=p.outputs, portOrder=p.order)
            if p.kind == "Chip":
                values["width"], values["height"] = p.size()
                data["Chip"]["name"] = p.name

        # Preserve explicit pin indices. Every wire is an ordinary player-editable path.
        for i, p in enumerate(self.nodes):
            if p.kind != "In" and not (p.kind == "Not" and not p.links):
                assert len(p.links) == (1 if p.kind == "Unpack" else p.inputs), (name, p)
            for pin, (src, out) in p.links.items():
                from_node = self.nodes[src]
                assert 0 <= out < from_node.outputs
                data = new("Wire", "wire")
                data["Wire"].update({"from": items[src]["id"], "to": items[i]["id"], "fromPin": out,
                                     "toPin": pin, "bends": []})
                data["Path"]["points"] = [[from_node.x, from_node.y], [p.x, p.y]]
                if from_node.kind == "Pack":
                    data["Path"]["width"] = 7.0

        header = dict(kind="circuit", name=name, whole=False, pieces=len(self.nodes),
                      wires=len(items) - len(self.nodes), inputs=len(self.ports["In"]),
                      outputs=len(self.ports["Out"]), uses=sorted(self.uses), device=False)
        # One entity per line keeps diffs readable without expanding these circuits into huge files.
        lines = ['{"format":"pixie-entities","version":1,"meta":' + json.dumps(header) + ',"entities":[']
        lines.append(",\n".join(json.dumps(e, separators=(",", ":")) for e in items))
        lines.append("]}")
        (CHIPS / (name + ".json")).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
        if section:
            page = page or level(section, title)
            entries.append((page, name, group or GROUPS[section - 1], title, detail))
            if component is not False:
                describe(section, component or title, title, notes or detail, page)


def fundamentals():
    for name, behavior in [
        ("AND", "High if every input is high."), ("OR", "High if any input is high."),
        ("NOT", "Invert a bit."), ("NAND", "Invert the AND result."), ("NOR", "Invert the OR result."),
        ("XOR", "Two inputs differ."), ("XNOR", "Two inputs match."), ("Buffer", "Copy a bit after a gate delay.")
    ]:
        describe(1, name, name, behavior, "Basic")
    c = Circuit()
    d, en = c.inp("D"), c.inp("EN")
    c.out("Y", c.both(d, en))
    c.out("DRIVE", en)
    c.out("Z", c.inv(en))
    c.publish("tri-state buffer", 1, "Tri-state buffer", "EN drives Y. Z marks a disconnected output.",
              "Binary encoding. EN=0 sets Z=1 and DRIVE=0. Use Y with DRIVE on the bus resolver. A single wire cannot carry Z.",
              "Tri-State Buffer", "Basic")
    c = Circuit()
    low, high = c.rails()
    c.out("LOW", low)
    c.out("HIGH", high)
    c.publish("constant", 1, "Constant", "Two fixed outputs. LOW is 0 and HIGH is 1.",
              "No input. An open inverter input supplies HIGH, then a second inverter supplies LOW.", page="Basic")
    describe(1, "Clock", "Clock", "Runs at a selectable rate. A rising edge updates clocked chips.", "Basic")
    describe(1, "Input", "Input port", "Click an unwired input to toggle it. In a chip it becomes a pin.", "Basic")
    describe(1, "Output", "Output port", "Indicator, pass-through and chip output pin.", "Basic")


def math_chips():
    for title, description in [
        ("Half adder", "A + B gives S and carry C."), ("Full adder", "A + B + Cin gives S and Cout."),
        ("Half subtractor", "A - B gives D and Borrow."), ("Full subtractor", "A - B - Bin gives D and Bout.")
    ]:
        describe(2, title.title(), title, description, "Basic" if "adder" in title else None)

    c = Circuit()
    a, b = c.word("A", 2), c.word("B", 2)
    p0 = c.both(a[0], b[0])
    p1, carry = c.chip("half adder", c.both(a[0], b[1]), c.both(a[1], b[0]))
    p2, p3 = c.chip("half adder", carry, c.both(a[1], b[1]))
    c.show("P", [p0, p1, p2, p3])
    c.publish("multiplier 2", 2, "Multiplier", "Multiply two unsigned 2-bit words into four bits.",
              "Four AND partial products and two half adders. A, B are unsigned 2-bit words. P is 4 bits.")

    c = Circuit()
    a, b = c.word("A"), c.word("B")
    zero = c.inv(c.either(*b))
    rem, quotient = c.const(0), []
    for i in reversed(range(4)):
        trial = [a[i]] + rem[:3]
        diff = c.add(trial, b, c.rails()[1])
        rem = c.select(trial, diff[:4], diff[4])
        quotient.insert(0, c.both(diff[4], c.inv(zero)))
    c.show("Q", quotient)
    c.show("R", rem)
    c.out("DIV0", zero)
    c.publish("divider 4", 2, "Divider", "Unsigned 4-bit quotient Q and remainder R.",
              "Four restoring divide stages. B=0 raises DIV0 and gives Q=0, R=A.")

    describe(2, "Comparator", "1-bit comparator", "LT, EQ and GT compare A with B.")
    describe(2, "Multiplexer (MUX)", "2-to-1 multiplexer", "Select A or B with S. A four-input variant is also included.")
    describe(2, "Demultiplexer (DEMUX)", "1-to-2 demultiplexer", "S routes D to Y0 or Y1.")
    describe(2, "Encoder", "Decimal encoder", "One of D0-D9 becomes a four-bit decimal code.")

    c = Circuit()
    d = c.word("D")
    c.show("Y", [c.either(d[3], c.both(d[1], c.inv(d[2]))), c.either(d[2], d[3])])
    c.out("VALID", c.either(*d))
    c.publish("priority encoder", 2, "Priority encoder", "Highest active D3–D0 wins. VALID marks a hit.",
              "Encode the highest active input. Y=0 and VALID=0 for an empty request.", "Priority Encoder")
    describe(2, "Decoder", "2-to-4 decoder", "A1,A0 select exactly one of Y0-Y3.")

    for rotate in (False, True):
        c = Circuit()
        word, shift, right = c.word("D"), c.word("S", 2), c.inp("RIGHT")

        def move(data, step):
            return [data[(i - step) % 4] if rotate or 0 <= i - step < 4 else c.rails()[0] for i in range(4)]

        for i in range(2):
            shifted = c.select(move(word, 1 << i), move(word, -(1 << i)), right)
            word = c.select(word, shifted, shift[i])
        c.show("Y", word)
        title = "Rotator" if rotate else "Barrel shifter"
        c.publish(title.lower(), 2, title, "Shift 0–3 places. RIGHT selects direction. " + ("Wrap bits." if rotate else "Zero fill."),
                  "D is 4 bits. S is a 2-bit distance. RIGHT=0 moves left. " +
                  ("Wrap discarded bits." if rotate else "Fill the vacated positions with zero."), title.title())

    for signed in (True, False):
        c = Circuit()
        d = c.word("D")
        c.show("Y", d + [d[-1] if signed else c.rails()[0]] * 4)
        title = "Sign extender" if signed else "Zero extender"
        c.publish(title.lower(), 2, title, "Extend 4 bits to 8 by copying " + ("the sign bit." if signed else "zeros into the upper half."),
                  component=title.title())

    for check in (False, True):
        c = Circuit()
        parity = c.xor(*c.word("D"))
        if check:
            c.out("ERR", c.xor(parity, c.inp("P")))
            c.publish("parity checker", 2, "Parity checker", "ERR flags odd parity across D3–D0 and P.",
                      "ERR is the XOR of the four data bits and P. Even numbers of bit errors can pass.", "Parity Checker")
        else:
            c.out("P", parity)
            c.publish("parity generator", 2, "Parity generator", "Append P to give a four-bit word even parity.",
                      component="Parity Generator")

    for title, function in (
        ("Leading zero counter", lambda v: 4 - v.bit_length()),
        ("Trailing zero counter", lambda v: (v & -v).bit_length() - 1 if v else 4),
        ("Population counter", int.bit_count),
    ):
        c = Circuit()
        c.show("N", c.table(c.word("D"), [function(i) for i in range(16)], 3))
        detail = {"Leading": "Count zeros from D3. An all-zero word gives 4.",
                  "Trailing": "Count zeros from D0. An all-zero word gives 4.",
                  "Population": "Count high bits in D3–D0. N ranges from 0 to 4."}[title.split()[0]]
        c.publish(title.lower(), 2, title, detail, component=title.title())

    c = Circuit()
    c.show("Y", c.word("D")[::-1])
    c.publish("bit reverser", 2, "Bit reverser", "Mirror four bits. D0 becomes Y3 and D3 becomes Y0.", component="Bit Reverser")

    c = Circuit()
    c.show("Y", c.table(c.word("N", 3), [(1 << min(i, 4)) - 1 for i in range(8)], 4))
    c.publish("bit mask generator", 2, "Bit mask generator", "Set the lowest N bits of a four-bit mask.",
              "N=0 gives 0000. N=1,2,3 give 0001,0011,0111. N>=4 gives 1111.", "Bit Mask Generator")


def shared_clock(c):
    return c.inp("CLK"), c.inp("CLR")


def store_array(c, rows, data, enables, clock, clear):
    return [c.register(data[i], enables[i], clock, clear) for i in range(rows)]


def read_array(c, words, address):
    for bit in address:
        words = [c.select(a, b, bit) for a, b in zip(words[::2], words[1::2], strict=True)]
    assert len(words) == 1
    return words[0]


def sequential():
    describe(3, "SR Latch", "SR latch", "Cross-coupled NOR gates. Keep S and R from being high together.")
    describe(3, "D Latch", "D latch", "Q follows D while E is high, then holds.", "Basic")
    c = Circuit()
    s, r = c.inp("S"), c.inp("R")
    clk, clr = shared_clock(c)
    (q, nq), drive = c.state()
    drive(c.both(c.either(q, s), c.inv(r)), clk, clr)
    c.out("Q", q)
    c.out("nQ", nq)
    c.publish("sr flip-flop", 3, "SR flip-flop", "Sample S and R on CLK. R takes priority.",
              "S=R=0 holds Q. S sets and R resets on the rising edge. Both high resets.", "SR Flip-Flop")
    for name, title, detail in [
        ("D Flip-Flop", "D flip-flop", "Capture D on a rising edge."),
        ("JK Flip-Flop", "JK flip-flop", "J sets, K clears, both toggle and neither holds."),
        ("T Flip-Flop", "T flip-flop", "Toggle on a rising edge if T is high."),
        ("Register", "4-bit register", "Capture D0-D3 together. Load-enabled, 8-bit and 32-bit variants are available."),
        ("Shift Register", "8-bit shift register", "SI enters Q0 and moves toward Q7.")
    ]:
        describe(3, name, title, detail, "Basic" if name == "D Flip-Flop" else None)

    c = Circuit()
    ra, rb, wa = c.word("RA", 2), c.word("RB", 2), c.word("WA", 2)
    d, we = c.word("D"), c.inp("WE")
    clk, clr = shared_clock(c)
    enables = [c.both(we, s) for s in c.chip("decoder 2 to 4", *wa)]
    words = store_array(c, 4, [d] * 4, enables, clk, clr)
    c.show("A", read_array(c, words, ra))
    c.show("B", read_array(c, words, rb))
    c.publish("register file", 3, "Register file", "Four 4-bit registers. Read two and write one.",
              "RA and RB read independently. WE stores D at WA on CLK. A and B follow the read addresses.", "Register File")
    describe(3, "Counter", "4-bit counter", "Count rising edges modulo 16.")

    c = Circuit()
    down, enable = c.inp("DOWN"), c.inp("EN")
    clk, clr = shared_clock(c)
    q, drive = c.state("load register 4")
    drive(*c.add(q, c.const(1), down)[:4], enable, clk, clr)
    c.show("Q", q)
    c.publish("up down counter", 3, "Up/down counter", "EN counts. DOWN reverses direction, modulo 16.", component="Up/Down Counter")

    for name in ("Ring counter", "Johnson counter", "LFSR"):
        c = Circuit()
        clk, clr = shared_clock(c)
        q, drive = c.state("register 4")
        if name == "Johnson counter":
            first = c.inv(q[3])
            info = "Invert Q3 and shift it into Q0. Eight states."
        else:
            seed = c.inv(c.either(*q))
            if name == "Ring counter":
                first = c.either(q[3], seed)
                info = "After CLR, the first edge seeds 0001. Rotate one 1."
            else:
                first = c.either(c.xor(q[3], q[2]), seed)
                info = "Feedback from Q3 XOR Q2. Cycle through 15 states."
        drive(first, *q[:3], clk, clr)
        c.show("Q", q)
        c.publish(name.lower(), 3, name, info, info + (" The all-zero state seeds itself on CLK." if name == "LFSR" else ""),
                  "Linear Feedback Shift Register (LFSR)" if name == "LFSR" else name.title())

    c = Circuit()
    bits = c.chip("counter 4", *shared_clock(c))
    for n, q in enumerate(bits):
        c.out("DIV" + str(2 << n), q)
    c.publish("frequency divider", 3, "Frequency divider", "Divide the input frequency by 2, 4, 8 and 16.",
              component="Frequency Divider")

    c = Circuit()
    d = c.inp("D")
    clk, clr = shared_clock(c)
    now = c.flop(d, clk, clr)
    prev = c.flop(now, clk, clr)
    c.out("RISE", c.both(now, c.inv(prev)))
    c.out("FALL", c.both(prev, c.inv(now)))
    c.publish("edge detector", 3, "Edge detector", "Report a sampled rise or fall for one clock cycle.", component="Edge Detector")

    c = Circuit()
    trigger = c.inp("TRIG")
    clk, clr = shared_clock(c)
    pulse = c.chip("edge detector", trigger, clk, clr)[0]
    c.out("PULSE", c.either(pulse, c.flop(pulse, clk, clr)))
    c.publish("pulse generator", 3, "Pulse generator", "A rising trigger starts a two-cycle pulse.",
              "Sample TRIG low before retriggering. Overlapping pulses merge.", "Pulse Generator")

    c = Circuit()
    d = c.inp("D")
    clk, clr = shared_clock(c)
    first = c.flop(d, clk, clr)
    c.out("STAGE1", first)
    c.out("Q", c.flop(first, clk, clr))
    c.publish("synchronizer", 3, "Synchronizer", "Sample D through two flip-flops on one clock.",
              "STAGE1 samples D. Q receives that value on the next edge. Analog metastability is outside the model.")

    c = Circuit()
    start, done = c.inp("START"), c.inp("DONE")
    clk, clr = shared_clock(c)
    (run, _), next_run = c.state()
    (complete, _), next_complete = c.state()
    idle = c.inv(c.either(run, complete))
    next_run(c.either(c.both(idle, start), c.both(run, c.inv(done))), clk, clr)
    next_complete(c.both(run, done), clk, clr)
    c.out("IDLE", idle)
    c.out("RUN", run)
    c.out("ACK", complete)
    c.publish("fsm", 3, "Finite state machine (FSM)", "START enters RUN. DONE gives one cycle of ACK.",
              "Three-state Moore machine. IDLE waits for START. RUN waits for DONE. ACK returns to IDLE.", "Finite State Machine (FSM)")


def storage():
    describe(4, "ROM", "ROM · 4 × 4 bits", "A1,A0 select the hardwired words 3, 5, 10, 12.")
    describe(4, "RAM", "RAM · 4 × 4 bits", "Read by address. WE and rising CLK write D. CLR resets every word.")

    c = Circuit()
    address, d, we = c.inp("A"), c.word("D"), c.inp("WE")
    words = []
    for select in (c.inv(address), address):
        enable = c.both(we, select)
        words.append([c.chip("d latch", bit, enable)[0] for bit in d])
    c.show("Q", c.select(*words, address))
    c.publish("sram", 4, "SRAM", "Two static 4-bit words. WE writes without a clock.",
              "Two rows of D latches. Hold A and D stable while WE is high. Lower WE before changing A. Write both rows before reading.")

    c = Circuit()
    a, b = c.word("A", 2), c.word("B", 2)
    da, db = c.word("DA"), c.word("DB")
    wa, wb = c.inp("WA"), c.inp("WB")
    clk, clr = shared_clock(c)
    sel_a, sel_b = c.chip("decoder 2 to 4", *a), c.chip("decoder 2 to 4", *b)
    words, clashes = [], []
    for sa, sb in zip(sel_a, sel_b):
        ea, eb = c.both(sa, wa), c.both(sb, wb)
        clashes.append(c.both(ea, eb))
        words.append(c.register(c.select(da, db, eb), c.either(ea, eb), clk, clr))
    c.show("QA", read_array(c, words, a))
    c.show("QB", read_array(c, words, b))
    c.out("CLASH", c.either(*clashes))
    c.publish("dual-port ram", 4, "Dual-port RAM", "Two reads and two writes. B wins a collision.",
              "Four 4-bit words. A and B address independent read/write ports. WA and WB commit DA and DB on the same edge. CLASH marks a write collision.", "Dual-Port RAM")

    for stack in (False, True):
        c = Circuit()
        d, push, pop = c.word("D"), c.inp("PUSH"), c.inp("POP")
        clk, clr = shared_clock(c)
        (valid, empty), set_valid = c.state()
        (full, _), set_full = c.state()
        first, put_first = c.state("register 4")
        second, put_second = c.state("register 4")
        take = c.both(pop, valid)
        put = c.both(push, c.either(c.inv(full), take))
        set_valid(c.either(put, full, c.both(valid, c.inv(take))), clk, clr)
        set_full(c.either(c.both(full, c.inv(take)), c.both(put, valid, c.either(c.inv(take), full))), clk, clr)
        if stack:
            new_first = c.select(c.select(first, second, take), d, put)
            new_second = c.select(second, first, c.both(put, c.inv(take)))
        else:
            refill = c.both(put, c.either(empty, c.both(take, c.inv(full))))
            new_first = c.select(c.select(first, second, take), d, refill)
            new_second = c.select(second, d, c.both(put, c.inv(refill)))
        put_first(*new_first, clk, clr)
        put_second(*new_second, clk, clr)
        c.show("Q", [c.both(x, valid) for x in first])
        c.out("EMPTY", empty)
        c.out("FULL", full)
        title = "LIFO" if stack else "FIFO"
        c.publish(title.lower(), 4, title, "Two 4-bit words. PUSH stores. POP removes the " + ("top." if stack else "front."),
                  "Q shows the " + ("newest" if stack else "oldest") + " word. POP on empty and PUSH on full do nothing. Simultaneous requests pop first, then push.")

    c = Circuit()
    d, age, we = c.word("D"), c.word("AGE", 2), c.inp("WE")
    clk, clr = shared_clock(c)
    p, write_ptr = c.state("register 4")
    plus = c.add(p, c.const(1))[:4]
    write_ptr(*c.select(p, plus, we), clk, clr)
    enables = [c.both(line, we) for line in c.chip("decoder 2 to 4", *p[:2])]
    words = store_array(c, 4, [d] * 4, enables, clk, clr)
    # The most recent index is (pointer - 1 - age) modulo four.
    index = c.add(p, c.add(age + c.const(0, 2), c.const(1))[:4], c.rails()[1])[:2]
    c.show("Q", read_array(c, words, index))
    c.show("NEXT", p[:2])
    c.publish("circular buffer", 4, "Circular buffer", "Keep four samples. AGE=0 reads the newest.",
              "WE appends D on CLK. NEXT wraps modulo 4. AGE=3 reads the oldest retained word. Unfilled rows read zero after CLR.", "Circular Buffer")

    c = Circuit()
    a, bank, d, we = c.word("A", 2), c.inp("BANK"), c.word("D"), c.inp("WE")
    clk, clr = shared_clock(c)
    banks = [c.chip("ram 4x4", *a, *d, c.both(we, selected), clk, clr) for selected in (c.inv(bank), bank)]
    c.show("Q", c.select(*banks, bank))
    c.publish("memory bank", 4, "Memory bank", "BANK selects one of two 4 × 4 RAMs.",
              "Eight 4-bit words. BANK is the high address bit and A1,A0 select a row.", "Memory Bank")

    c = Circuit()
    req, wr = c.inp("REQ"), c.inp("WR")
    clk, clr = shared_clock(c)
    seen = c.flop(req, clk, clr)
    accept = c.both(req, c.inv(seen), c.inv(clr))
    c.out("RD", c.both(accept, c.inv(wr)))
    c.out("WE", c.both(accept, wr))
    c.out("ACK", c.flop(accept, clk, clr))
    c.publish("memory controller", 4, "Memory controller", "One read or write strobe per REQ. ACK follows.",
              "Hold REQ and WR stable until CLK. WE or RD is active before the edge. ACK then lasts a cycle. Sample REQ low to rearm.", "Memory Controller")

    c = Circuit()
    a, d, fill, invalid = c.word("A", 2), c.word("D"), c.inp("FILL"), c.inp("INV")
    clk, clr = shared_clock(c)
    hits, data = [], []
    for sel in (c.inv(a[0]), a[0]):
        enable = c.both(sel, fill)
        (tag, _), write_tag = c.state()
        (valid, _), write_valid = c.state()
        write_tag(c.mux(tag, a[1], enable), clk, clr)
        write_valid(c.both(c.either(valid, enable), c.inv(c.both(sel, invalid))), clk, clr)
        hits.append(c.both(sel, valid, c.inv(c.xor(tag, a[1]))))
        data.append(c.register(d, enable, clk, clr))
    hit = c.either(*hits)
    c.show("Q", [c.both(bit, hit) for bit in c.select(*data, a[0])])
    c.out("HIT", hit)
    c.out("MISS", c.inv(hit))
    c.publish("cache", 4, "Cache", "Two direct-mapped lines. Compare tag and valid.",
              "A0 indexes a 4-bit line and A1 is its tag. CLK with FILL stores D. INV invalidates the indexed line and wins over FILL. Misses read zero.")

    c = Circuit()
    req, hit, ready = c.inp("REQ"), c.inp("HIT"), c.inp("READY")
    clk, clr = shared_clock(c)
    (busy, idle), update = c.state()
    miss = c.both(idle, req, c.inv(hit))
    update(c.either(miss, c.both(busy, c.inv(ready))), clk, clr)
    fill = c.both(busy, ready)
    c.out("FETCH", c.either(miss, busy))
    c.out("FILL", fill)
    c.out("WAIT", c.either(miss, c.both(busy, c.inv(ready))))
    c.out("ACK", c.either(c.both(req, idle, hit), fill))
    c.publish("cache controller", 4, "Cache controller", "Hit acknowledges. A miss waits for READY and fills.",
              "Read-through controller. Pulse REQ and hold the address. On a miss FETCH remains high until READY. Present fill data before that edge.", "Cache Controller")


def buses():
    c = Circuit()
    d = c.word("D")
    packed = c.node("Pack", "", 4, 1, d)
    c.show("Y", c.node("Unpack", "", 4, 4, packed))
    c.publish("bus 4", 5, "Bus", "Four bits share one internal bus. Trace D to Y.",
              "Four individual inputs and outputs. Open the chip to see a real packed bus between the adapters.")
    describe(5, "Bus Splitter", "Bus splitter (unpack)", "Separate a bus into individual bits. Match the merger width.")
    describe(5, "Bus Merger", "Bus merger (pack)", "Collect parallel bits. Connect the thick output to one or more matching splitters.")

    c = Circuit()
    a, b, direction, en = c.word("A"), c.word("B"), c.inp("DIR"), c.inp("EN")
    to_a = c.both(en, direction)
    to_b = c.both(en, c.inv(direction))
    c.show("TOA", [c.both(bit, to_a) for bit in b])
    c.show("TOB", [c.both(bit, to_b) for bit in a])
    c.out("OEA", to_a)
    c.out("OEB", to_b)
    c.publish("bus transceiver", 5, "Bus transceiver", "EN enables transfer. DIR=0 sends A to B.",
              "Separate 4-bit receive and drive pins. OEA or OEB marks the driven side. EN=0 disconnects both sides logically.", "Bus Transceiver")

    c = Circuit()
    r = c.word("R")
    index = c.chip("priority encoder", *r)
    grant = c.chip("decoder 2 to 4", *index[:2])
    c.show("G", [c.both(line, index[2]) for line in grant])
    c.out("VALID", index[2])
    c.publish("bus arbiter", 5, "Bus arbiter", "Grant one of four requests. R3 has priority.",
              "Combinational fixed priority. G is one-hot or zero. A continuous high-priority request can starve lower requests.", "Bus Arbiter")

    c = Circuit()
    a, ea, b, eb = c.inp("A"), c.inp("EA"), c.inp("B"), c.inp("EB")
    conflict = c.both(ea, eb, c.xor(a, b))
    c.out("Y", c.either(c.both(a, ea), c.both(b, eb)))
    c.out("Z", c.inv(c.either(ea, eb)))
    c.out("CONFLICT", conflict)
    c.publish("bus resolver", 5, "Bus resolver", "Two drivers. Detect floating and conflicting data.", component=False)

    c = Circuit()
    c.out("Y", c.chip("mux 4", *c.word("D"), *c.word("S", 2))[0])
    c.publish("bit selector", 5, "Bit selector", "S1,S0 choose one of four bits.", component="Bit Selector")

    c = Circuit()
    d, offset = c.word("D"), c.word("S", 2)
    c.show("Y", c.chip("barrel shifter", *d, *offset, c.rails()[1])[:2])
    c.publish("bit extractor", 5, "Bit extractor", "Take two bits starting at S. Zero fill above D3.", component="Bit Extractor")

    c = Circuit()
    d, bit, offset = c.word("D"), c.inp("BIT"), c.word("S", 2)
    sel = c.chip("decoder 2 to 4", *offset)
    c.show("Y", [c.mux(a, bit, s) for a, s in zip(d, sel)])
    c.publish("bit inserter", 5, "Bit inserter", "Replace D[S] with BIT. Keep the other three bits.", component="Bit Inserter")

    c = Circuit()
    a, b, sa, sb = c.word("A", 2), c.word("B", 2), c.inp("SX"), c.inp("SY")
    c.show("X", c.select(a, b, sa))
    c.show("Y", c.select(a, b, sb))
    c.publish("crossbar switch", 5, "Crossbar switch", "Route two 2-bit inputs to X and Y independently.",
              "SX and SY each select A=0 or B=1. Broadcast, swap or pass through.", "Crossbar Switch")

    c = Circuit()
    si = c.inp("SI")
    clk, clr = shared_clock(c)
    q, drive = c.state("register 4")
    drive(si, *q[:3], clk, clr)
    c.show("Q", q)
    c.publish("serial to parallel", 5, "Serial-to-parallel converter", "Shift SI into Q0. Send the most significant bit first.",
              component="Serial-to-Parallel Converter")

    c = Circuit()
    d, load = c.word("D"), c.inp("LOAD")
    clk, clr = shared_clock(c)
    q, drive = c.state("register 4")
    drive(*c.select(q[1:] + c.const(0, 1), d, load), clk, clr)
    c.out("SO", q[0])
    c.publish("parallel to serial", 5, "Parallel-to-serial converter", "LOAD captures D. Shift out the low bit first.",
              "Clock with LOAD high. Read SO before each subsequent shift with LOAD low. Zero fills the top bit.", "Parallel-to-Serial Converter")


def fp_result(a, b, multiply):
    # Magnitudes in half units. All 16 codes are finite, including both zero signs.
    magnitudes = (0, 1, 2, 3, 4, 6, 8, 12)

    def decode(code):
        return (-1 if code & 8 else 1) * magnitudes[code & 7]

    x, y = decode(a), decode(b)
    quarters = x * y if multiply else 2 * (x + y)
    nearest = min(range(8), key=lambda i: (abs(abs(quarters) - 2 * magnitudes[i]), i % 2))
    negative = 8 if quarters < 0 and nearest else 0
    return nearest + negative + (16 if abs(quarters) > 24 else 0)


def units():
    c = Circuit()
    a, b, op = c.word("A"), c.word("B"), c.word("OP", 2)
    arith = c.add(a, b, op[0])
    logical = [c.mux(c.both(x, y), c.xor(x, y), op[0]) for x, y in zip(a, b)]
    y = c.select(arith[:4], logical, op[1])
    c.show("Y", y)
    c.out("C", c.both(arith[4], c.inv(op[1])))
    c.out("Z", c.inv(c.either(*y)))
    c.out("N", y[-1])
    c.publish("alu", 6, "Arithmetic logic unit (ALU)", "4-bit OP 00 add, 01 subtract, 10 AND, 11 XOR.",
              "Modulo 16. C is carry on add, no-borrow on subtract and zero for logic. Z marks zero and N is the sign bit.", "Arithmetic Logic Unit (ALU)")

    for multiply, name in enumerate(("fp4 add", "fp4 multiply")):
        c = Circuit()
        a, b = c.word("A"), c.word("B")
        lut = [fp_result(v & 15, v >> 4, multiply) for v in range(256)]
        result = c.table(a + b, lut, 5)
        c.show("Y", result[:4])
        c.out("OV", result[4])
        c.publish(name)

    c = Circuit()
    a, b, mul = c.word("A"), c.word("B"), c.inp("MUL")
    y = c.select(c.chip("fp4 add", *a, *b), c.chip("fp4 multiply", *a, *b), mul)
    c.show("Y", y[:4])
    c.out("OV", y[4])
    c.publish("fpu", 6, "Floating point unit (FPU)", "Finite FP4 E2M1. MUL selects multiply or add.",
              "Two 4-bit operands. MUL=0 adds, MUL=1 multiplies. Selection trees implement finite E2M1, ties to even, saturation at ±6 and OV on overflow.", "Floating Point Unit (FPU)")

    c = Circuit()
    base, index, offset = c.word("B"), c.word("I", 2), c.word("D", 2)
    scaled = [c.rails()[0], *index, c.rails()[0]]
    disp = offset + [offset[-1]] * 2
    c.show("A", c.add(c.add(base, scaled)[:4], disp)[:4])
    c.publish("agu", 6, "Address generation unit (AGU)", "Base + twice the index + signed offset.",
              "A = B + 2*I + D modulo 16. I is unsigned 2-bit and D is signed 2-bit.", "Address Generation Unit (AGU)")

    c = Circuit()
    address, d, valid, store = c.word("A", 2), c.word("D"), c.inp("VALID"), c.inp("STORE")
    clock, clear = shared_clock(c)
    we = c.both(valid, store)
    load = c.both(valid, c.inv(store))
    word = c.chip("ram 4x4", *address, *d, we, clock, clear)
    c.show("Q", c.register(word, load, clock, clear))
    c.out("DONE", c.flop(valid, clock, clear))
    c.publish("lsu", 6, "Load/store unit (LSU)", "VALID transfers a word. STORE selects write.",
              "Local 4 × 4 RAM. Rising CLK with VALID and STORE writes D at A. A load captures that word into Q. DONE samples VALID.", "Load/Store Unit (LSU)")

    c = Circuit()
    a, b, en = c.word("A", 2), c.word("B", 2), c.inp("EN")
    clk, clr = shared_clock(c)
    acc, drive = c.state("load register 4")
    product = c.chip("multiplier 2", *a, *b)
    total = c.add(acc, product)
    drive(*total[:4], en, clk, clr)
    c.show("Q", acc)
    c.publish("mac", 6, "Multiply-accumulate unit (MAC)", "Add a 2 × 2-bit product to a 4-bit accumulator.",
              "On enabled CLK, Q becomes Q + A*B modulo 16. A and B are unsigned 2-bit values.", "Multiply-Accumulate Unit (MAC)")

    c = Circuit()
    a, b = c.word("A", 2), c.word("B", 2)
    # Two's complement multiplication. The sign-bit partial product subtracts twice A.
    extended = a + [a[1], a[1]]
    first = [c.both(x, b[0]) for x in extended]
    second = [c.rails()[0]] + [c.both(x, b[1]) for x in extended[:3]]
    c.show("P", c.add(first, second, c.rails()[1])[:4])
    c.publish("integer multiplication unit", 6, "Integer multiplication unit", "Signed 2-bit operands give a signed 4-bit product.",
              "Two's complement. Each operand is in -2 to 1. P is the exact signed 4-bit product.", "Integer Multiplication Unit")

    c = Circuit()
    a, b = c.word("A"), c.word("B")

    def conditional_negate(x, sign):
        negative = c.add(c.const(0), x, c.rails()[1])[:4]
        return c.select(x, negative, sign)

    results = c.chip("divider 4", *conditional_negate(a, a[3]), *conditional_negate(b, b[3]))
    c.show("Q", conditional_negate(results[:4], c.xor(a[3], b[3])))
    c.show("R", conditional_negate(results[4:8], a[3]))
    c.out("DIV0", results[8])
    c.out("OV", c.both(a[3], c.inv(c.either(*a[:3])), *b))
    c.publish("integer division unit", 6, "Integer division unit", "Signed 4-bit division. Round toward zero.",
              "R takes the sign of A. DIV0 gives Q=0 and R=A. -8 divided by -1 wraps to -8 with OV high.", "Integer Division Unit")

    c = Circuit()
    a, b = c.word("A"), c.word("B")
    products = [c.chip("multiplier 2", *a[i:i+2], *b[i:i+2]) for i in (0, 2)]
    c.show("Y", c.add(*products))
    c.publish("vpu", 6, "Vector processing unit (VPU)", "Dot product of two vectors with two unsigned lanes.",
              "A and B each hold two unsigned 2-bit lanes. Y is the 5-bit sum of the two pairwise products.", "Vector Processing Unit (VPU)")

    c = Circuit()
    a, b, sub = c.word("A"), c.word("B"), c.inp("SUB")
    y = []
    for i in (0, 2):
        lhs, rhs = a[i:i+2] + c.const(0, 2), b[i:i+2] + c.const(0, 2)
        y += c.add(lhs, rhs, sub)[:2]
    c.show("Y", y)
    c.publish("simd", 6, "SIMD execution unit", "Add or subtract two lanes with independent carries.",
              "One SUB bit controls both 2-bit lanes. Each lane wraps modulo 4. No carry passes between lanes.", "SIMD Execution Unit")

    c = Circuit()
    base, offset, z, nz = c.word("BASE"), c.word("OFF"), c.inp("Z"), c.inp("NZ")
    taken = c.xor(z, nz)
    target = c.add(base, offset)[:4]
    c.out("TAKEN", taken)
    c.show("Y", c.select(base, target, taken))
    c.publish("branch execution unit", 6, "Branch execution unit", "Choose BASE or BASE + OFF with Z and NZ.",
              "NZ=0 takes a branch on zero. NZ=1 takes it on nonzero. Add the 4-bit relative displacement modulo 16 when taken.", "Branch Execution Unit")

    c = Circuit()
    a, b, sub = c.word("A"), c.word("B"), c.inp("SUB")
    result = c.add(a, b, sub)
    c.out("Z", c.inv(c.either(*result[:4])))
    c.out("N", result[3])
    c.out("C", result[4])
    c.out("V", c.both(c.inv(c.xor(a[3], b[3], sub)), c.xor(a[3], result[3])))
    c.publish("condition code unit", 6, "Condition code unit", "Flags for a four-bit addition or subtraction.",
              "Z zero, N negative, C carry or no-borrow, V signed overflow. SUB selects subtraction.", "Condition Code Unit")

    c = Circuit()
    result, memory = c.word("R"), c.word("M")
    dest, sel, valid, en = c.word("RD", 2), c.inp("MEM"), c.inp("VALID"), c.inp("EN")
    c.show("D", c.select(result, memory, sel))
    c.show("WA", dest)
    c.out("WE", c.both(valid, en))
    c.publish("writeback unit", 6, "Writeback unit", "Select result or memory and qualify the write.",
              "MEM selects M over R. WA copies RD. WE requires VALID and EN. Connect D, WA and WE to the register file.", "Writeback Unit")


def index():
    # Keep the catalog and Markdown in lesson order even for parts built from their neighbors.
    for section, first in INTRODUCE_FIRST.items():
        slots = [i for i, e in enumerate(entries) if e[2] == GROUPS[section-1]]
        group = [entries[i] for i in slots]
        rank = {name: i for i, name in enumerate(first)}
        group.sort(key=lambda e: rank.get(e[1], len(first)))
        positions = {entry[3]: i for i, entry in enumerate(group)}
        components[section].sort(key=lambda row: positions[row[2]])
        for i, entry in zip(slots, group, strict=True):
            entries[i] = entry
    rows = ["// Generated by tools/catalog.py. Edit the chip definitions there."]
    for page, name, group, title, detail in entries:
        args = ", ".join(json.dumps(s, ensure_ascii=False) for s in (name, group, title, detail))
        rows.append(f"    ChipEntry(P::{page}, {args}),")
    (ROOT / "src" / "ExtendedCatalog.inc").write_text("\n".join(rows) + "\n", encoding="utf-8", newline="\n")
    counts = [len(components[i]) for i in range(1, len(SECTIONS)+1)]
    assert counts == [13, 23, 19, 11, 11, 12, 8, 8, 8, 11, 13], counts
    assert len(set(row[0] for rows in components.values() for row in rows)) == sum(counts)
    lines = [
        "# LogicSandbox component reference", "",
        "The seven sections cover **137 component families**. Open the catalog with **C**, choose the indicated tab, "
        "type the part name and click the canvas to place a copy. Double-click a chip to inspect the circuit. "
        "Choose **Try** for a wired experiment, or **Shift+Enter** on a selected gate or chip. Additional widths and instruments are available.", "",
        "Read [the guide](GUIDE.md) for the first experiments and controls. The tables below describe the actual teaching models. "
        "Each numbered bit starts at 0 for the least significant bit. For example, A3 through A0 equal 0101 for 5. "
        "Unsigned arithmetic is the default. Signed integers use two's complement. A clocked write occurs on a rising edge. "
        "Pulse CLR before using a chip with a clear pin and allow signals to settle before changing the clock.", "",
        "**Electrical model.** A wire carries Boolean data or a packed word. Disconnection is explicit in DRIVE and Z. "
        "Connect the Y and DRIVE pins of two tri-state buffers to A/EA and B/EB of the bus resolver. "
        "Ignore Y if Z or CONFLICT is high. Physical high impedance, propagation tolerances and analog faults are outside this model.", "",
        "**Floating point.** FP4 has one sign bit, two exponent bits and one fraction bit. "
        "Magnitude codes 000 through 111 represent 0, 0.5, 1, 1.5, 2, 3, 4 and 6 in order. Bit 3 negates the magnitude. "
        "Both input zero signs are accepted. The output zero is positive. There are no infinities or NaNs. "
        "Try 0011 and 0100 for 1.5 and 2. With MUL high, expect 0101 for 3.", "",
    ]
    for i, section in enumerate(SECTIONS, start=1):
        if i == 7:
            lines.extend(["## 7. Instruction components", "",
                          "Start with **Examples → Run a 4-bit CPU** and **Examples → Pause a pipeline**. "
                          "The two complete systems also appear as placeable chips in Advanced. "
                          "See the [processor guide](PROCESSOR.md) for the instruction format, program and timing. "
                          "Open [Program an 8-bit CPU](CPU8.md) in Examples to combine the pipeline, interrupt controller "
                          "and programmable instruction slots in a single circuit.", ""])
        heading = f"## {i}. {section}" if i <= 6 else f"### 7.{i-6}. {section}"
        lines.extend([heading, "", "| Component | Tab | Catalog entry | Behavior and limits |",
                      "| --- | --- | --- | --- |"])
        lines.extend("| " + " | ".join(row) + " |" for row in components[i])
        lines.append("")
    (ROOT / "COMPONENTS.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"{sum(counts)} families, {len(entries)} additional catalog entries")


if __name__ == "__main__":
    fundamentals()
    math_chips()
    sequential()
    storage()
    buses()
    units()
    build_instructions(Circuit)
    build_cpu8(Circuit)
    index()
