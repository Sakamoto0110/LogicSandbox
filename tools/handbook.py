"""Make the player handbook and wiring appendix. Python 3.10+, ReportLab 4.

    python tools/handbook.py --bin bin/sdk-0.6/Release
Use --shots instead to reuse a directory of logic-shot renders from this build.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
from functools import lru_cache
import json
import os
from pathlib import Path
import re
import subprocess

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas

ROOT = Path(__file__).resolve().parents[1]
CHIPS = ROOT / "starter" / "chips"
OUTPUT = ROOT / "output" / "pdf" / "LogicSandbox-Handbook.pdf"
W, H = A4
L, R = 43, W - 43
NAVY, INK, GRAY = "#0F1929", "#17253B", "#475D73"
MINT, GOLD, GREEN = "#77E2C8", "#FFD36B", "#006B60"
PAPER, SKY, LINE = "#FFFFFF", "#ECF6F4", "#D0DEDF"
BLUE = "#2B5B9B"
ACCENTS = {"Basic": GREEN, "Intermediate": BLUE, "Advanced": "#744087"}
SECTIONS = ("Fundamental logic", "Combinational logic", "Sequential logic", "Memory and storage",
            "Buses and routing", "Functional units")
SHOTS = {"lamp": "first light", "truth": "truth tables", "adder": "add two bits",
         "clock": "count pulses", "memory": "address memory", "alu": "try alu",
         "fpu": "try fpu", "digit": "keypad to display demo", "fifo": "try fifo",
         "calculator": "modular calculator", "catalog": None, "bench": None}


def capture(folder, binary):
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, PIXIE_USER_DATA=str(folder / "private-profile"))
    for name, circuit in SHOTS.items():
        size = "1280x720" if name == "calculator" else "1120x630"
        args = ["--example", circuit] if circuit else (["--catalog", "basic"] if name == "catalog" else ["--paused", "on"])
        if name == "calculator":
            args += ["--seconds", "30", "--pinpad", "A12K3K="]
        else:
            args += ["--seconds", "0.55"]
        subprocess.run([binary / "logic-shot.exe", ROOT, folder / (name + ".png"), "--size", size, *args],
                       cwd=ROOT, env=env, check=True)
    for item in lessons():
        if item.chip:
            subprocess.run([binary / "logic-shot.exe", ROOT, folder / f"try-{item.key}.png", "--size", "1120x630",
                            "--example", "try " + item.key, "--seconds", "0.65"], cwd=ROOT, env=env, check=True)


@lru_cache(None)
def circuit(key):
    return json.loads((CHIPS / (key + ".json")).read_text(encoding="utf-8"))


@lru_cache(None)
def ports(key):
    ends = defaultdict(list)
    for entity in circuit(key)["entities"]:
        data = entity["components"]
        part = data.get("Piece", {})
        if part.get("kind") in ("In", "Out"):
            x, y = data["Transform2D"]["position"]
            order = part.get("portOrder", -1)
            ends[part["kind"]].append((order if order >= 0 else 100000, y, x, part["label"]))
    return tuple([r[3] for r in sorted(ends[k])] for k in ("In", "Out"))


def group(names):
    compact, i = [], 0
    while i < len(names):
        match = re.fullmatch(r"(.+?)0", names[i])
        j = i + 1
        if match:
            while j < len(names) and names[j] == match[1] + str(j - i):
                j += 1
        compact.append(names[i] if j == i + 1 else f"{names[i]}..{names[j - 1]}")
        i = j
    return "   ".join(compact) or "No input"


def primitive_ports(title):
    return {
        "Clock": ("Rate setting", "CLK"),
        "Input": ("Switch or wire", "A"),
        "Output": ("A", "Indicator and pin"),
        "Bus Splitter": ("Packed bus", "Bit 0 .. bit N-1"),
        "Bus Merger": ("Bit 0 .. bit N-1", "Packed bus"),
    }.get(title, ("A" if title in ("NOT", "Buffer") else "A   B", "Y"))


@dataclass
class Lesson:
    title: str
    key: str
    purpose: str
    steps: list[str]
    check: str
    chapter: int
    level: str
    catalog: str
    note: str
    number: int

    @property
    def chip(self):
        return (CHIPS / (self.key + ".json")).is_file()

    @property
    def mark(self):
        return "part-" + str(self.number)


def lessons():
    metadata = {}
    for line in (ROOT / "COMPONENTS.md").read_text(encoding="utf-8").splitlines():
        if line.startswith("| ") and not line.startswith(("| Component |", "| ---")):
            name, level, catalog, note = (v.strip() for v in line.split("|")[1:-1])
            metadata[name] = (level, catalog, note)
    result = []
    chapter = 0
    for line in (ROOT / "docs" / "handbook" / "assembly.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("# "):
            assert line[2:] == SECTIONS[chapter]
            chapter += 1
        elif line.strip():
            label, key, purpose, first, second, third, trial = line.split("|")
            level, catalog, note = metadata.pop(label)
            item = Lesson(label, key, purpose, [first, second, third], trial, chapter, level, catalog, note, len(result) + 1)
            assert item.chip or key == catalog, (key, catalog)
            result.append(item)
    assert not metadata and len(result) == 89 and sum(l.chip for l in result) == 76
    return result


def ref_name(p):
    kind = p["Piece"]["kind"]
    if kind == "Chip":
        return p["Chip"]["name"]
    return {"Out": "Output", "Splitter": "Isolated crossing", "Pack": "Bus merger", "Unpack": "Bus splitter",
            "Relay": "Relay"}.get(kind, kind.upper())


def wiring(key):
    """Return a parts list and exact top-level pin assignments from the serialized circuit."""
    nets, devices, sources = {}, {}, {}
    for e in circuit(key)["entities"]:
        data = e["components"]
        if "Wire" in data:
            w = data["Wire"]
            dest = w["to"], w.get("toPin", 0)
            assert dest not in nets
            nets[dest] = w["from"], w.get("fromPin", 0)
        else:
            devices[e["id"]] = data
    ids = {}
    for ident, data in devices.items():
        part = data["Piece"]
        if part["kind"] == "In":
            sources[ident, 0] = part["label"]
        elif part["kind"] != "Out":
            ref = ids[ident] = f"U{len(ids)+1:02}"
            outputs = ports(ref_name(data))[1] if "Chip" in data else (
                ["X", "Y"] if part["kind"] == "Splitter" else
                [str(i) for i in range(part["inputs"])] if part["kind"] == "Unpack" else ["Y"])
            for j, pin in enumerate(outputs):
                sources[ident, j] = ref if len(outputs) == 1 else f"{ref}.{pin}"

    parts = Counter()
    rows = []
    links = 0
    for ident, data in devices.items():
        p = data["Piece"]
        kind = p["kind"]
        if kind == "In":
            continue
        name = ref_name(data)
        if kind == "Out":
            ref, name, inputs = p["label"], "Output", ["in"]
        else:
            ref = ids[ident]
            parts[name] += 1
            inputs = ports(name)[0] if "Chip" in data else (
                ["X", "Y"] if kind == "Splitter" else ["bus"] if kind == "Unpack" else
                [str(i) for i in range(p["inputs"])])
        assigns = []
        for i, pin in enumerate(inputs):
            src = nets.get((ident, i))
            if src is not None:
                assert src in sources, (key, src)
                links += 1
            assigns.append(f"{pin}={sources[src] if src else 'open'}")
        rows.append((ref, name, "   ".join(assigns)))
    assert links == len(nets), (key, links, len(nets))
    return parts, rows


def width(text, font, points):
    return pdfmetrics.stringWidth(text, font, points)


def wrap(text, font, points, room):
    lines = []
    for word in text.split():
        if not lines or width(lines[-1] + " " + word, font, points) > room:
            lines.append(word)
        else:
            lines[-1] += " " + word
    return lines


class Book:
    def __init__(self, shots, target):
        pdfmetrics.registerFont(TTFont("Inter", str(ROOT / "assets" / "inter-regular.ttf")))
        self.c = Canvas(str(target), pagesize=A4, pageCompression=1, invariant=1)
        self.c.setTitle("LogicSandbox | Digital logic handbook")
        self.c.setAuthor("LogicSandbox")
        self.c.setSubject("Using the sandbox and building 89 logic component families")
        self.shots = shots
        self.items = lessons()
        self.sheets = {}
        self.page_map = {}
        self.parts = {}
        self.section_start = 11
        page = self.section_start + len(self.items)
        queue = list(dict.fromkeys(item.key for item in self.items if item.chip))
        queue.extend(["bus resolver", "load register 4", "add sub 4"])
        for key in queue:
            if key in self.sheets:
                continue
            self.parts[key], raw = wiring(key)
            self.page_map[key] = page
            groups = [[]]
            remaining = 602
            for ref, name, pins in raw:
                lines = wrap(pins, "Inter", 9.6, R - 220)
                height = 11 + 13 * len(lines)
                if remaining < height:
                    groups.append([])
                    remaining = 602
                groups[-1].append((ref, name, lines, height))
                remaining -= height
            self.sheets[key] = groups
            page += len(groups)
            for child in circuit(key)["meta"]["uses"]:
                if child not in queue:
                    queue.append(child)
        self.count = page - 1

    def rect(self, x, y, w, h, color):
        self.c.setFillColor(HexColor(color))
        self.c.rect(x, y, w, h, stroke=0, fill=1)

    def line(self, x, y, x2, y2, color=LINE, thickness=0.65):
        self.c.setStrokeColor(HexColor(color))
        self.c.setLineWidth(thickness)
        self.c.line(x, y, x2, y2)

    def text(self, text, x, y, size=11, font="Inter", color=INK, room=None, align="left"):
        if room is not None and width(text, font, size) > room:
            size = min(size, size * room / width(text, font, size))
            assert size >= 7.3, (self.c.getPageNumber(), text, size)
        self.c.setFillColor(HexColor(color))
        self.c.setFont(font, size)
        method = {"left": self.c.drawString, "right": self.c.drawRightString, "center": self.c.drawCentredString}[align]
        method(x, y, text)

    def para(self, text, x, y, room, size=11, leading=16, color=INK, limit=None):
        for line in wrap(text, "Inter", size, room):
            assert limit is None or y >= limit, (self.c.getPageNumber(), line, y, limit)
            self.text(line, x, y, size, color=color)
            y -= leading
        return y

    def link(self, name, x, y, w, h):
        self.c.linkRect("", name, (x, y, x + w, y + h), relative=0, thickness=0)

    def shot(self, key, x, top, w):
        h = w * 9 / 16
        self.c.drawImage(str(self.shots / (key + ".png")), x, top - h, width=w, height=h)
        return top - h

    def header(self, mark, trail, title=None, level=0):
        self.c.bookmarkPage(mark)
        if title:
            self.c.addOutlineEntry(title, mark, level, closed=True)
        self.text("LogicSandbox", L, H-34, 11, "Helvetica-Bold", GREEN)
        self.text(trail, R, H-34, 9, "Helvetica-Bold", GRAY, align="right")
        self.line(L, H-46, R, H-46)

    def finish(self):
        self.line(L, 46, R, 46)
        self.text("CONTENTS", L, 27, 8.6, "Helvetica-Bold", GREEN)
        self.link("start", L-2, 18, 68, 22)
        self.text("COMPONENT INDEX", L+88, 27, 8.6, "Helvetica-Bold", GREEN)
        self.link("index-0", L+86, 18, 100, 22)
        self.text(f"{self.c.getPageNumber():03}   /   {self.count:03}", R, 27, 9, "Helvetica-Bold", GRAY, align="right")
        self.c.showPage()

    def cover(self):
        self.c.bookmarkPage("cover")
        self.c.addOutlineEntry("LogicSandbox", "cover")
        self.rect(0, 0, W, H, NAVY)
        self.rect(L, H - 65, 44, 4, MINT)
        self.text("DIGITAL LOGIC     /     PLAYER HANDBOOK", L, H-97, 11, "Helvetica-Bold", MINT)
        self.text("LogicSandbox", L-2, H-171, 57, "Helvetica-Bold", PAPER)
        self.text("From a switch and a lamp to a working calculator", L, H-211, 17, "Inter", "#C2D5DE")
        y = self.shot("lamp", L, H-257, R-L)
        self.text("First light", L, y-20, 11, "Helvetica-Bold", GOLD)
        self.text("The lamp lights only when both switches are on.", L+70, y-20, 10, color="#C2D5DE")
        for i, (big, small) in enumerate((("89", "component builds"), ("95", "wired trials"), ("11", "guided examples"))):
            x = L + i * 178
            self.text(big, x, 167, 28, "Helvetica-Bold", PAPER)
            self.text(small, x, 146, 11, color="#B8CDD7")
        self.line(L, 112, R, 112, "#365063")
        self.text("START THE LAB  >", L, 74, 11, "Helvetica-Bold", MINT)
        self.link("start", L, 57, 166, 40)
        self.text("FIND A COMPONENT  >", R, 74, 11, "Helvetica-Bold", MINT, align="right")
        self.link("index-0", R-157, 57, 157, 40)
        self.c.showPage()

    def start(self):
        self.header("start", "FIELD GUIDE     /     GETTING STARTED", "How to use this book")
        self.text("What can one bit do?", L, 748, 30, "Helvetica-Bold")
        self.para("LogicSandbox began with a simple challenge on PixieEngine. Wire a power source through a gate and light a lamp. The next challenge was reuse. A small circuit could become a chip, and chips could form an eight-bit adder. The calculator takes the same idea much further.",
                  L, 711, R-L, 12, 18)
        y = 596
        for title, mark, page in (("Open a bench and light a lamp", "lab-0", 3), ("Find a part and test it", "lab-1", 4),
                                  ("Turn a circuit into a chip", "lab-2", 5), ("Write a word into memory", "lab-3", 6),
                                  ("Import the calculator", "lab-4", 7), ("Fundamental and combinational logic", "index-0", 8),
                                  ("Sequential logic and storage", "index-1", 9), ("Buses and functional units", "index-2", 10),
                                  ("Wiring sheets for the catalog chips", "wiring-0", self.section_start + 89)):
            self.line(L, y+21, R, y+21)
            self.text(title, L+2, y, 11.6)
            self.text(f"{page:03}", R-2, y, 11, "Helvetica-Bold", GREEN, align="right")
            self.link(mark, L, y-8, R-L, 29)
            y -= 35
        self.rect(L, 71, R-L, 182, SKY)
        self.text("Read a wiring sheet", L+17, 224, 14, "Helvetica-Bold", GREEN)
        self.para("Each U number identifies one part on that sheet. B=U03.Q means wire output Q of part U03 to input B of this part. A single-output source needs only its U number. Numbered pins start at zero. X and Y on an isolated crossing are the horizontal and vertical channels.",
                  L+17, 199, R-L-34, 10.8, 15.5)
        self.para("Build every part before closing feedback loops. An open input reads low. For multi-bit words, A0 is the least significant bit. Wait for signals to settle before clocking the next operation.",
                  L+17, 116, R-L-34, 10.5, 14.5, limit=77)
        self.finish()

    def lab(self, number, title, key, caption, sections):
        self.header(f"lab-{number}", f"FIELD GUIDE     /     0{number+1}", title)
        self.text(title, L, 749, 27, "Helvetica-Bold", room=R-L)
        y = self.shot(key, L, 719, R-L)
        self.text(caption, L, y-17, 9.4, "Inter", GRAY, room=R-L)
        y -= 54
        for heading, body in sections:
            self.text(heading, L, y, 13, "Helvetica-Bold", GREEN)
            y = self.para(body, L, y-21, R-L, 11, 16, limit=61) - 19
        self.finish()

    def guide(self):
        self.lab(0, "Light a lamp", "bench", "A new bench is empty and paused at normal speed.", [
            ("Open the player", "Extract the Windows archive to a folder, keep its contents together and run LogicSandbox.exe. Select Start sandbox or press Enter. The last save stays available through Ctrl+O."),
            ("Wire your first circuit", "Choose a switch with 1, click the left side of the bench and press Esc. Choose a lamp with 2, place it on the right and press Esc. Click the solid output dot on the switch, then the input ring on the lamp. Press Space to run. Click the switch."),
            ("Make a prediction", "Choose Try first light on an empty bench or open First light in Examples. A is high and B is low. Which switch must you change to light the lamp? Turn B on, then turn A off. The AND gate needs both inputs high."),
            ("Follow time", "Pause with Space and press the period key to advance one step. Each wire takes 0.1 simulation seconds. A yellow path carries a high bit. A crossing between separate outputs leaves them independent.")])
        self.lab(1, "Find a part and test it", "catalog", "The counts on the tabs update while you type. Delete clears the filter.", [
            ("Three levels", "Press C. Basic covers the first gates and one-bit memories. Intermediate includes arithmetic, buses, registers, RAM and ROM. Advanced adds controllers, caches and functional units. Examples opens a complete circuit."),
            ("Search across levels", "Type a name or function. Tab and Shift+Tab keep the query when switching tabs. Use the wheel or Page Up and Page Down to browse. Click a card or press Enter, then click the canvas to place copies. Esc releases the tool."),
            ("Try a prewired circuit", "Click Try on a chip or gate, or press Shift+Enter. Confirm replacement if another circuit is open. Toggle the labeled inputs and read the indicators. Press H to hide or restore the live panel. Ctrl+Z can undo the import."),
            ("Run an arithmetic test", "In Advanced search for ALU and choose Try. A starts at 5 and B at 2. The sum is 7. Turn OP0 on for subtraction. Wait for Y to settle to 3.")])
        self.lab(2, "Turn a circuit into a chip", "adder", "Both inputs are high. Carry followed by Sum is binary 10, or decimal 2.", [
            ("Build from the boundary inward", "Put two input ports on the left and two output ports on the right. Select each and press L to label A, B, S and C. Use a separate port for every signal that must cross the boundary."),
            ("Reuse your design", "Feed A and B into an XOR and an AND. Send XOR to S and AND to C. Drag a box around all six pieces and press T. Give the template a distinct name and press Enter. Tab opens your templates. Place a copy on the bench."),
            ("Inspect or change a copy", "Double-click a chip to go inside. Esc returns one level. E unlocks the current instance. Build chip draws an editable boundary. Finish chip lets you save a named version. Use a different name to keep earlier work."),
            ("Save the right scope", "Ctrl+S saves the selection. Click empty space first to save the whole bench. Ctrl+O lists personal circuits and portable packages. A save preserves structure and settings. Transient memory and signals restart when loaded.")])
        self.lab(3, "Write a word into memory", "memory", "The input word is 0101. The selected address still holds 0000 before the first write.", [
            ("Store 5", "Open Examples and select Write to RAM. Press CLR, then wait for the pulse to end. Leave both address switches low. D2 and D0 are high. Turn WE on and pulse CLK once. Read Q3 through Q0 as 0101."),
            ("Store 13 somewhere else", "Turn A0 on and wait. The selected row now reads zero. Raise D3 to make 1101 and pulse CLK. Lower WE and toggle A0 between addresses 0 and 1. The display alternates between 5 and 13."),
            ("Explain the result", "The address decoder allows only one register to load. The other registers feed their current values back to their own inputs. Four multiplexers continuously select the output word. Reads require no clock."),
            ("Compare storage models", "Read a ROM has four fixed words. SRAM uses a level-sensitive write enable. Dual-port RAM has independent address paths. FIFO and LIFO use the same word size but remove data in different orders.")])
        self.lab(4, "Import the calculator", "calculator", "A holds 12, B holds 3 and the lower-right display reads 15.", [
            ("Load only when you want it", "Select Explore examples at startup or use C and Examples. Choose Modular calculator. Confirm replacement if needed. The player reconstructs 65,944 pieces and 98,018 wires, so this example may take several seconds."),
            ("Use the physical controls", "Press AC and wait. Keep SUB off. Enter 1, 2, OK, 3, OK on the keypad. Wait for A and B to settle before pressing compute. Look for 15. Turn SUB on, then press compute again. The answer changes to 9."),
            ("Explore one layer at a time", "Double-click calculator core. Follow one data path into a register or adder. Use the mouse wheel to zoom, middle drag to pan and Esc to return. Home frames the circuit. Open all reveals the hierarchy and can be expensive."),
            ("Keep a personal copy", "Deselect everything, press Ctrl+S and choose a new name. The built-in example stays available. The next launch opens the empty workbench. Use Ctrl+O to open your saved design.")])

    def index(self, i):
        first = 2*i+1
        self.header(f"index-{i}", f"COMPONENT INDEX     /     {i+1} OF 3", f"Index {i+1}")
        self.text("Find a component", L, 754, 26, "Helvetica-Bold")
        self.text("Select a row to open the build. Its tab and catalog name are listed on the component page.",
                  L, 729, 10.4, "Inter", GRAY)
        y = 698
        for section in (first, first + 1):
            self.rect(L, y-7, R-L, 24, NAVY)
            self.text(f"{section}    {SECTIONS[section-1]}", L+9, y, 11.2, "Helvetica-Bold", PAPER)
            self.text("CATALOG TAB", R-139, y+1, 8.4, "Helvetica-Bold", MINT)
            self.text("PAGE", R-11, y+1, 8.4, "Helvetica-Bold", MINT, align="right")
            y -= 22
            for lesson in self.items:
                if lesson.chapter != section:
                    continue
                self.text(f"{lesson.number:02}", L+9, y, 8.5, "Helvetica-Bold", GRAY)
                self.text(lesson.title, L+34, y, 10.1, room=315)
                self.text(lesson.level, R-139, y, 9, "Inter", ACCENTS[lesson.level])
                self.text(f"{self.section_start+lesson.number-1:03}", R-11, y, 9, "Helvetica-Bold", GREEN, align="right")
                self.link(lesson.mark, L, y-3, R-L, 14.5)
                self.line(L, y-4.3, R, y-4.3, "#E7EEEE", 0.4)
                y -= 14.2 if i == 0 else 16.6 if i == 1 else 21
            y -= 18
        for j, label in enumerate(("1  Gates and arithmetic", "2  State and storage", "3  Routing and units")):
            x = L + j * 176
            self.text(label, x, 67, 9.7, "Helvetica-Bold", GREEN if i == j else GRAY)
            self.link(f"index-{j}", x, 62, 160, 18)
        self.finish()

    def lesson(self, item):
        assert self.c.getPageNumber() == self.section_start + item.number - 1
        if self.items[item.number-2].chapter != item.chapter:
            self.c.bookmarkPage(f"chapter-{item.chapter}")
            self.c.addOutlineEntry(SECTIONS[item.chapter-1], f"chapter-{item.chapter}", 0, closed=True)
        self.header(item.mark, f"{item.chapter}     /     {SECTIONS[item.chapter-1].upper()}", item.title, 1)
        accent = ACCENTS[item.level]
        self.text(f"BUILD   {item.number:02}    /    89", L, 764, 10.2, "Helvetica-Bold", accent)
        self.text(item.level + "    /    " + item.catalog, R, 764, 10.3, "Inter", GRAY, room=342, align="right")
        self.text(item.title, L-1, 723, 26, "Helvetica-Bold", room=R-L+1)
        self.para(item.purpose, L, 695, R-L, 12.4, 17, GRAY, limit=676)
        left, right = [group(p) for p in ports(item.key)] if item.chip else primitive_ports(item.title)
        self.rect(L, 586, R-L, 76, NAVY)
        self.rect(L, 586, 3, 76, MINT)
        for i, (tag, value) in enumerate((("INPUTS", left), ("OUTPUTS", right))):
            x = L+16+i*254
            self.text(tag, x, 640, 9, "Helvetica-Bold", MINT if i == 0 else GOLD)
            lines = wrap(value, "Inter", 10.6, 220)
            assert len(lines) <= 2, (item.title, value, lines)
            for k, text in enumerate(lines):
                self.text(text, x, 617-k*14, 10.6, "Inter", PAPER)
        self.line(W/2, 597, W/2, 652, "#31455B")
        self.text("Build the circuit", L, 551, 15.3, "Helvetica-Bold")
        y = 518
        for i, instruction in enumerate(item.steps):
            self.rect(L, y-5, 21, 21, accent)
            self.text(str(i+1), L+10.5, y+0.9, 11, "Helvetica-Bold", PAPER, align="center")
            bottom = self.para(instruction, L+34, y, R-L-34, 11.5, 16, limit=285)
            y = min(y-71, bottom-15)
        self.rect(L, 183, R-L, 92, SKY)
        self.text("Test it", L+15, 251, 12.5, "Helvetica-Bold", GREEN)
        self.para(item.check, L+15, 228, R-L-30, 11.1, 15.2, limit=193)
        if item.chip:
            listing = "   /   ".join(f"{count} × {item}" for item, count in self.parts[item.key].items())
            self.text("INSIDE THE CATALOG CHIP", L, 152, 9, "Helvetica-Bold", GRAY)
            self.para(listing or "Direct connections between ports", L, 132, R-L, 9.6, 13.3, GRAY, limit=92)
            index = list(self.sheets).index(item.key)
            self.text(f"OPEN WIRING SHEET    >    {self.page_map[item.key]:03}", L, 69, 9.3, "Helvetica-Bold", accent)
            self.link(f"wiring-{index}", L, 60, 192, 23)
        else:
            self.text("USING A NATIVE PART", L, 152, 9, "Helvetica-Bold", GRAY)
            self.para(item.note, L, 132, R-L, 10.5, 14.5, GRAY, limit=88)
            self.text("NATIVE COMPONENT", L, 69, 9.3, "Helvetica-Bold", accent)
        self.text("BACK TO SECTION INDEX", R, 69, 9.3, "Helvetica-Bold", GRAY, align="right")
        self.link(f"index-{(item.chapter-1)//2}", R-175, 60, 175, 23)
        self.finish()

    def appendix(self):
        self.c.bookmarkPage("appendix")
        self.c.addOutlineEntry("Wiring sheets", "appendix", 0, closed=True)
        for i, (key, pages) in enumerate(self.sheets.items()):
            assert self.c.getPageNumber() == self.page_map[key]
            for j, page in enumerate(pages):
                self.header(f"wiring-{i}" if not j else f"wiring-{i}-{j}", f"WIRING SHEETS     /     {j+1} OF {len(pages)}",
                            key if not j else None, 1)
                self.text(key, L, 753, 24, "Helvetica-Bold", room=R-L)
                self.text("Read each assignment as destination pin = source. Click a nested chip name to see its wiring.",
                          L, 728, 10.3, "Inter", GRAY, room=R-L)
                self.rect(L, 689, R-L, 23, NAVY)
                for title, x in [("REF", L+7), ("PART", L+52), ("CONNECTIONS", 216)]:
                    self.text(title, x, 696, 8.8, "Helvetica-Bold", PAPER)
                y = 687
                for n, (ref, name, lines, height) in enumerate(page):
                    if n % 2 == 0:
                        self.rect(L, y-height, R-L, height, "#F1F6F7")
                    self.text(ref, L+7, y-15, 9, "Helvetica-Bold", INK, room=40)
                    self.text(name, L+52, y-15, 9, "Inter", GREEN if name in self.sheets else INK, room=116)
                    if name in self.sheets:
                        self.link(f"wiring-{list(self.sheets).index(name)}", L+51, y-height, 117, height)
                    for line in lines:
                        self.text(line, 216, y-15, 9.6, "Inter", INK, room=R-220)
                        y -= 13
                    y -= 11
                assert y >= 83
                if j == len(pages) - 1 and y >= 332 and any(item.key == key for item in self.items):
                    w = min(R-L, (y-120) * 16 / 9)
                    self.text("TRY     /     WIRED TEST BENCH", L, y-25, 9.2, "Helvetica-Bold", GREEN)
                    self.shot("try-" + key, (W-w)*0.5, y-37, w)
                for item in self.items:
                    if item.key == key:
                        self.text("RETURN TO BUILD    >    " + item.title, L, 64, 9.5, "Helvetica-Bold", GREEN)
                        self.link(item.mark, L, 56, 345, 20)
                self.text("PIN KEY    >    002", R, 64, 9.5, "Helvetica-Bold", GRAY, align="right")
                self.link("start", R-110, 56, 110, 20)
                self.finish()

    def render(self):
        self.cover()
        self.start()
        self.guide()
        for i in range(3):
            self.index(i)
        for item in self.items:
            self.lesson(item)
        self.appendix()
        assert self.c.getPageNumber() == self.count + 1
        self.c.save()
        print(f"{self.count} pages, {len(self.items)} builds and {len(self.sheets)} chip wiring lists")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--shots", type=Path)
    source.add_argument("--bin", type=Path)
    args = parser.parse_args()
    shots = args.shots or ROOT / "build" / "handbook"
    if args.bin:
        capture(shots, args.bin.resolve())
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    Book(shots, OUTPUT).render()


if __name__ == "__main__":
    main()
