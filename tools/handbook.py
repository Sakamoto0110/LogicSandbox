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
from instructions import INSTRUCTION_SECTIONS

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.utils import ImageReader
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
            "Buses and routing", "Functional units", *INSTRUCTION_SECTIONS)
INDEX_SECTIONS = ((1, 2), (3, 4), (5, 6), (7, 8, 9), (10, 11))


def section_id(number):
    return str(number) if number <= 6 else f"7.{number-6}"


def index_of(chapter):
    return next(i for i, sections in enumerate(INDEX_SECTIONS) if chapter in sections)


SHOTS = {"lamp": "first light", "truth": "truth tables", "adder": "add two bits",
         "clock": "count pulses", "memory": "address memory", "alu": "try alu",
         "fpu": "try fpu", "digit": "keypad to display demo", "fifo": "try fifo",
         "calculator": "modular calculator", "catalog": None, "bench": None,
         "cpu-loop": "teaching cpu", "cpu-end": "teaching cpu", "stages": "pipeline lab",
         "cpu8": "8-bit cpu", "cpu8-irq": "8-bit cpu", "cpu8-editor": "8-bit cpu", "advanced": None}
PULSES = {"cpu-loop": 4, "cpu-end": 17, "stages": 2, "cpu8": 4, "cpu8-irq": 13}


def capture(folder, binary):
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, PIXIE_USER_DATA=str(folder / "private-profile"))
    for name, circuit in SHOTS.items():
        size = "1280x720" if name in PULSES or name in ("calculator", "advanced", "cpu8-editor") else "1120x630"
        args = ["--example", circuit] if circuit else (["--catalog", "basic"] if name == "catalog" else ["--paused", "on"])
        if name == "advanced":
            args = ["--catalog", "advanced", "--seconds", "0.55"]
        elif name == "cpu8-editor":
            args += ["--program", "on", "--seconds", "1"]
        elif name in PULSES:
            args += ["--pulses", str(PULSES[name]), "--seconds", "75"]
            if name == "cpu8-irq":
                args += ["--irq-at", "4"]
        elif name == "calculator":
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
    assert not metadata and len(result) == 137 and sum(l.chip for l in result) == 124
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


def processor_pages(source="PROCESSOR.md"):
    """Use one source for the printed lab and the standalone, searchable GitHub guide."""
    parts = (ROOT / source).read_text(encoding="utf-8").split("\n## ")[1:]
    pages = []
    for part in parts:
        chunks = part.strip().split("\n\n")
        title, intro = chunks[:2]
        refs = re.findall(r"`([^`]+)`", chunks[-1])
        assert chunks[-1].startswith("**Inspect**") and len(refs) == 3, title
        heads = chunks[3:-1:2]
        assert all(h.startswith("### ") for h in heads) and len(chunks) == 4 + 2 * len(heads), title
        sections = [(h[4:], s) for h, s in zip(heads, chunks[4:-1:2], strict=True)]
        pages.append((title, intro, chunks[2], sections, refs))
    assert len(pages) == (8 if source == "CPU8.md" else 15)
    return pages


class Book:
    def __init__(self, shots, target):
        pdfmetrics.registerFont(TTFont("Inter", str(ROOT / "assets" / "inter-regular.ttf")))
        self.c = Canvas(str(target), pagesize=A4, pageCompression=1, invariant=1)
        self.c.setTitle("LogicSandbox | Digital logic handbook")
        self.c.setAuthor("LogicSandbox")
        self.c.setSubject("137 component builds, a 4-bit processor and a programmable 8-bit CPU")
        self.c.setKeywords("LogicSandbox, digital logic, processor lab, MIT License")
        self.shots = shots
        self.items = lessons()
        self.sheets = {}
        self.page_map = {}
        self.parts = {}
        self.course = processor_pages()
        self.first_index = 9 + len(self.course)
        self.cpu8 = processor_pages("CPU8.md")
        self.byte_start = self.first_index + len(INDEX_SECTIONS)
        self.section_start = self.byte_start + len(self.cpu8)
        page = self.section_start + len(self.items)
        queue = list(dict.fromkeys(item.key for item in self.items if item.chip))
        queue.extend(["teaching cpu", "pipeline lab", "pipeline cpu 8", "bus resolver", "load register 4", "add sub 4"])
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
        self.count = page  # The final page carries the project license.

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
        # Let ReportLab key the image by its pixels, so the checkout path never changes the PDF.
        image = ImageReader(str(self.shots / (key + ".png")))
        self.c.drawImage(image, x, top - h, width=w, height=h)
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
        self.text("PROCESSOR LAB", L+212, 27, 8.6, "Helvetica-Bold", GREEN)
        self.link("processor", L+210, 18, 96, 22)
        self.text("8-BIT CPU", L+319, 27, 8.6, "Helvetica-Bold", GREEN)
        self.link("byte-0", L+316, 18, 73, 22)
        self.text(f"{self.c.getPageNumber():03}   /   {self.count:03}", R, 27, 9, "Helvetica-Bold", GRAY, align="right")
        self.c.showPage()

    def cover(self):
        self.c.bookmarkPage("cover")
        self.c.addOutlineEntry("LogicSandbox", "cover")
        self.rect(0, 0, W, H, NAVY)
        self.rect(L, H - 65, 44, 4, MINT)
        self.text("DIGITAL LOGIC     /     PLAYER HANDBOOK", L, H-97, 11, "Helvetica-Bold", MINT)
        self.text("LogicSandbox", L-2, H-171, 57, "Helvetica-Bold", PAPER)
        self.text("From the first lit lamp to a programmable 8-bit CPU", L, H-211, 17, "Inter", "#C2D5DE")
        y = self.shot("lamp", L, H-257, R-L)
        self.text("First light", L, y-20, 11, "Helvetica-Bold", GOLD)
        self.text("The lamp lights only when both switches are on.", L+70, y-20, 10, color="#C2D5DE")
        for i, (big, small) in enumerate(((str(len(self.items)), "component builds"), ("145", "wired trials"), ("14", "guided examples"))):
            x = L + i * 178
            self.text(big, x, 167, 28, "Helvetica-Bold", PAPER)
            self.text(small, x, 146, 11, color="#B8CDD7")
        self.line(L, 112, R, 112, "#365063")
        self.text("START THE LAB  >", L, 74, 11, "Helvetica-Bold", MINT)
        self.link("start", L, 57, 166, 40)
        self.text("PROCESSOR LAB  >", W/2, 74, 11, "Helvetica-Bold", MINT, align="center")
        self.link("processor", W/2-67, 57, 134, 40)
        self.text("FIND A COMPONENT  >", R, 74, 11, "Helvetica-Bold", MINT, align="right")
        self.link("index-0", R-157, 57, 157, 40)
        self.c.showPage()

    def start(self):
        self.header("start", "FIELD GUIDE     /     GETTING STARTED", "How to use this book")
        self.text("What can one bit do?", L, 748, 30, "Helvetica-Bold")
        self.para("LogicSandbox began with a simple challenge on PixieEngine. Wire a power source through a gate and light a lamp. A small circuit can become a chip, and chips can form an eight-bit adder. The same idea now powers a calculator and a processor that runs a stored program.",
                  L, 711, R-L, 12, 18)
        y = 601
        for title, mark, page in (("Open a bench and light a lamp", "lab-0", 3), ("Find a part and test it", "lab-1", 4),
                                  ("Turn a circuit into a chip", "lab-2", 5), ("Write a word into memory", "lab-3", 6),
                                  ("Import the calculator", "lab-4", 7), ("Processor lab and program trace", "processor", 8),
                                  ("1-2     Fundamental and combinational logic", "index-0", self.first_index),
                                  ("3-4     Sequential logic and storage", "index-1", self.first_index+1),
                                  ("5-6     Buses and functional units", "index-2", self.first_index+2),
                                  ("7.1-7.3     Fetch, decode and control", "index-3", self.first_index+3),
                                  ("7.4-7.5     Flow and pipeline", "index-4", self.first_index+4),
                                  ("Program an 8-bit CPU and define new instructions", "byte-0", self.byte_start),
                                  ("Wiring sheets for chips and systems", "wiring-0", self.section_start + len(self.items)),
                                  ("MIT License", "license", self.count)):
            self.line(L, y+21, R, y+21)
            self.text(title, L+2, y, 11.6)
            self.text(f"{page:03}", R-2, y, 11, "Helvetica-Bold", GREEN, align="right")
            self.link(mark, L, y-5, R-L, 24)
            y -= 24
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
            ("Three levels", "Press C. Basic starts with gates and one-bit storage. Intermediate includes arithmetic, buses, registers, RAM and ROM. Advanced adds functional units and processor parts. Use its topic buttons to narrow the list. Examples opens a complete circuit."),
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

    def processor(self):
        assert self.c.getPageNumber() == 8
        self.header("processor", "SECTION 7     /     PROCESSOR LAB", "Processor lab")
        self.text("How does a byte run a circuit?", L, 745, 27, "Helvetica-Bold", room=R-L)
        self.para("Start with a working 4-bit CPU, follow its program and change one instruction. Then isolate the circuits that handle timing, interrupts and unfinished work. Select a lesson below. At the foot of each lesson, click a chip to open its exact wiring.",
                  L, 707, R-L, 11.8, 17)
        self.rect(L, 543, R-L, 86, NAVY)
        self.text("OPEN A WORKING SYSTEM", L+15, 607, 9.8, "Helvetica-Bold", MINT)
        self.text("C    >    Examples    >    Run a 4-bit CPU    or    Pause a pipeline",
                  L+15, 582, 12.5, "Helvetica-Bold", PAPER)
        self.text("To place one chip, choose Advanced. Use the topic filters or type a name. Delete resets both.",
                  L+15, 560, 10, "Inter", "#C6D9E1", room=R-L-30)
        y = 514
        for i, (title, _, _, _, _) in enumerate(self.course):
            if i % 2 == 0:
                self.rect(L, y-7, R-L, 24, "#F0F6F7")
            self.text(f"{i+1:02}", L+10, y, 9.8, "Helvetica-Bold", GREEN)
            self.text(title, L+43, y, 11.1, room=365)
            self.text(f"{i+9:03}", R-12, y, 10.1, "Helvetica-Bold", GREEN, align="right")
            self.link(f"cpu-{i}", L, y-7, R-L, 24)
            y -= 24
        self.para("Ready to write your own instructions? The 8-bit lab combines a three-stage pipeline, four interrupt inputs and a source editor. Click here to open page 29.",
                  L, 130, R-L, 10.8, 15, GRAY, limit=93)
        self.link("byte-0", L, 91, R-L, 53)
        self.text("7.1-7.3    FETCH, DECODE AND CONTROL    >", L, 68, 9.5, "Helvetica-Bold", GREEN)
        self.link("index-3", L, 59, 240, 22)
        self.text("7.4-7.5    FLOW AND PIPELINE    >", R, 68, 9.5, "Helvetica-Bold", GREEN, align="right")
        self.link("index-4", R-216, 59, 216, 22)
        self.finish()
        for i, page in enumerate(self.course):
            self.processor_lesson(i, *page)

    def processor_table(self, table, top, available):
        rows = [[cell.strip() for cell in row.strip("|").split("|")] for row in table.splitlines()]
        del rows[1]
        assert all(len(row) == len(rows[0]) for row in rows)
        height = min(available / len(rows), 32.0)
        assert height >= 17.4, (rows[0], height)
        size = min(10.5, height * 0.485)
        padding = 12
        while True:
            widths = [padding + max(width(value, "Helvetica-Bold" if r == 0 else "Inter", size)
                                     for r, value in enumerate(column)) for column in zip(*rows)]
            if sum(widths) <= R-L or size <= 8.5:
                break
            size -= 0.15
        slack = R-L-sum(widths)
        if slack < 0:
            widths = [w * (R-L)/sum(widths) for w in widths]
        else:
            widths = [w + slack / len(widths) for w in widths]
        for i, row in enumerate(rows):
            y = top - (i+1) * height
            self.rect(L, y, R-L, height, NAVY if i == 0 else "#F0F6F7" if i%2 else "#FBFCFD")
            x = L
            for j, (value, col) in enumerate(zip(row, widths)):
                self.text(value, x + padding/2, y + (height-size)*0.5 + 1.1, size,
                          "Helvetica-Bold" if i == 0 else "Inter",
                          MINT if i == 0 else GREEN if j == 0 else INK, room=col-padding+0.2)
                x += col
            self.line(L, y, R, y, LINE if i else NAVY, 0.45)
        return top - len(rows)*height

    def datapath(self, top, available):
        # Parallel paths settle before a rising edge. The boxes link to real circuit sheets.
        paths = [
            ("FETCH", ("PC", "program counter"), ("ROM", "instruction memory"),
             ("EXT selects D", "mux 2"), ("Decode", "instruction decoder")),
            ("DATA", ("A and operand", "operand decoder"), ("ALU", "alu"),
             ("Choose result", "mux 2"), ("A if WA", "load register 4")),
            ("FLOW", ("PC + 1", "pc incrementer"), ("Or target", "branch target generator"),
             ("Next PC", "next pc selector"), ("PC if PCEN", "program counter"))]
        height = min(available, 186)
        assert height > 144
        self.rect(L, top-height, R-L, height, NAVY)
        pitch = (R-L-66)/4
        for i, (tag, *nodes) in enumerate(paths):
            y = top - (i+0.5)*height/3
            self.text(tag, L+12, y-3, 9, "Helvetica-Bold", MINT)
            for j, (word, key) in enumerate(nodes):
                x = L+60+j*pitch
                self.rect(x, y-16, pitch-18, 32, "#22394B")
                self.text(word, x+(pitch-18)/2, y-3, 10.3, "Helvetica-Bold", PAPER, align="center", room=pitch-24)
                self.link(f"wiring-{list(self.sheets).index(key)}", x, y-16, pitch-18, 32)
                if j < 3:
                    self.line(x+pitch-16, y, x+pitch-3, y, GOLD, 1.1)
                    for d in (-1, 1):
                        self.line(x+pitch-3, y, x+pitch-7, y+d*3, GOLD, 1.1)
        return top-height

    def processor_lesson(self, i, title, intro, visual, sections, refs, byte=False):
        assert self.c.getPageNumber() == (self.byte_start if byte else 9)+i
        if byte:
            self.header(f"byte-{i}", f"8-BIT CPU     /     {i+1:02} OF {len(self.cpu8)}", title, 1)
        else:
            self.header(f"cpu-{i}", f"PROCESSOR LAB     /     {i+1:02} OF {len(self.course)}", title, 1)
        self.text(title, L, 748, 26, "Helvetica-Bold", room=R-L)
        top = self.para(intro, L, 714, R-L, 11.8, 16.8, GRAY, limit=664) - 9
        is_table = visual.startswith("|")
        minimum = 17.5 * (len(visual.splitlines())-1) if is_table else 224
        for size in (11.5, 11.3, 11.1, 10.9, 10.7, 10.5, 10.3, 10.1):
            leading = size * 1.395
            space = sum(34 + len(wrap(p, "Inter", size, R-L))*leading for _, p in sections)
            available = top - 119 - space
            if available >= minimum:
                break
        assert available >= minimum, (title, available, minimum)
        if is_table:
            bottom = self.processor_table(visual, top, available)
        elif visual.startswith("```text"):
            bottom = self.datapath(top, available)
        else:
            match = re.fullmatch(r"!\[(.+)\]\(docs/handbook/(.+)\.png\)", visual)
            assert match, visual
            w = min(R-L, (available-20)*16/9)
            bottom = self.shot(match[2], (W-w)*0.5, top, w)-17
            self.text(match[1], W/2, bottom, 9.1, "Inter", GRAY, room=R-L, align="center")
        gap = min(20, max(0, (bottom - 119 - space) / len(sections)))
        y = bottom - 25 - gap/2
        for heading, para in sections:
            self.text(heading, L, y, 13.7, "Helvetica-Bold", GREEN, room=R-L)
            y = self.para(para, L, y-20, R-L, size, leading, limit=102) - 14 - gap
        self.text("WIRING SHEETS", L, 87, 8.5, "Helvetica-Bold", GRAY)
        if byte:
            next_page = (i+1) % len(self.cpu8)
            label = "NEXT LESSON" if next_page else "FIRST LESSON"
            self.text(f"{label}    >    {self.byte_start+next_page:03}", R, 87, 8.5, "Helvetica-Bold", GREEN, align="right")
            self.link(f"byte-{next_page}", R-121, 82, 121, 16)
        else:
            self.text("ALL LESSONS    >    008", R, 87, 8.5, "Helvetica-Bold", GREEN, align="right")
            self.link("processor", R-121, 82, 121, 16)
        for j, key in enumerate(refs):
            x = L + j*171
            text = f"{key}   {self.page_map[key]:03}"
            self.rect(x, 54, 166, 25, SKY)
            self.text(text, x+83, 62.5, 9.4, "Helvetica-Bold", GREEN, room=153, align="center")
            self.link(f"wiring-{list(self.sheets).index(key)}", x, 54, 166, 25)
        self.finish()

    def index(self, i):
        self.header(f"index-{i}", f"COMPONENT INDEX     /     {i+1} OF {len(INDEX_SECTIONS)}", f"Index {i+1}")
        self.text("Find a component", L, 754, 26, "Helvetica-Bold")
        self.text("Select a row to open the build. Its tab and catalog name are listed on the component page.",
                  L, 729, 10.4, "Inter", GRAY)
        y = 698
        for section in INDEX_SECTIONS[i]:
            self.rect(L, y-7, R-L, 24, NAVY)
            self.text(f"{section_id(section)}    {SECTIONS[section-1]}", L+9, y, 11.2, "Helvetica-Bold", PAPER)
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
                self.link(lesson.mark, L, y-3, R-L, 14)
                self.line(L, y-4.3, R, y-4.3, "#E7EEEE", 0.4)
                y -= (14.2, 16.6, 21, 19.2, 20.6)[i]
            y -= 18
        assert y >= 49
        for j, label in enumerate(("1-2   Logic", "3-4   State", "5-6   Units", "7.1-3   Control", "7.4-5   Pipeline")):
            x = L + j * 104
            self.text(label, x, 67, 9.1, "Helvetica-Bold", GREEN if i == j else GRAY)
            self.link(f"index-{j}", x, 62, 96, 18)
        self.finish()

    def lesson(self, item):
        assert self.c.getPageNumber() == self.section_start + item.number - 1
        if self.items[item.number-2].chapter != item.chapter:
            self.c.bookmarkPage(f"chapter-{item.chapter}")
            self.c.addOutlineEntry(section_id(item.chapter) + "   " + SECTIONS[item.chapter-1], f"chapter-{item.chapter}", 0, closed=True)
        self.header(item.mark, f"{section_id(item.chapter)}     /     {SECTIONS[item.chapter-1].upper()}", item.title, 1)
        accent = ACCENTS[item.level]
        self.text(f"BUILD   {item.number:03}    /    {len(self.items)}", L, 764, 10.2, "Helvetica-Bold", accent)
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
        self.link(f"index-{index_of(item.chapter)}", R-175, 60, 175, 23)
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
                if key in ("teaching cpu", "pipeline lab"):
                    self.text("RETURN TO PROCESSOR LAB    >    008", L, 64, 9.5, "Helvetica-Bold", GREEN)
                    self.link("processor", L, 56, 265, 20)
                if key == "pipeline cpu 8":
                    self.text("RETURN TO THE 8-BIT LAB    >    029", L, 64, 9.5, "Helvetica-Bold", GREEN)
                    self.link("byte-0", L, 56, 265, 20)
                self.text("PIN KEY    >    002", R, 64, 9.5, "Helvetica-Bold", GRAY, align="right")
                self.link("start", R-110, 56, 110, 20)
                self.finish()

    def license_page(self):
        title, credit, *terms = (ROOT / "LICENSE").read_text(encoding="utf-8").strip().split("\n\n")
        self.header("license", "PROJECT     /     SHARING AND REUSE", title)
        self.text(title, L, 746, 30, "Helvetica-Bold")
        self.text(credit, L, 709, 13, "Helvetica-Bold", GREEN)
        y = 658
        for text in terms:
            y = self.para(text, L, y, R-L, 11.5, 18, limit=303) - 22
        self.line(L, 270, R, 270)
        self.rect(L, 87, R-L, 153, SKY)
        self.text("Sharing a lesson", L+17, 210, 15, "Helvetica-Bold", GREEN)
        self.para("The MIT License covers the original LogicSandbox circuits, code, examples, artwork and documentation. Keep this page with the handbook. Include LICENSE with copies of the project.",
                  L+17, 184, R-L-34, 10.8, 15.5, limit=147)
        self.para("Inter is licensed under the SIL Open Font License 1.1. The Windows download includes assets/inter-license.txt and the notices folder for bundled dependencies.",
                  L+17, 124, R-L-34, 10.5, 14.5, limit=94)
        self.finish()

    def render(self):
        self.cover()
        self.start()
        self.guide()
        self.processor()
        for i in range(len(INDEX_SECTIONS)):
            self.index(i)
        self.c.bookmarkPage("byte-lab")
        self.c.addOutlineEntry("Program an 8-bit CPU", "byte-lab", 0, closed=True)
        for i, page in enumerate(self.cpu8):
            self.processor_lesson(i, *page, byte=True)
        for item in self.items:
            self.lesson(item)
        self.appendix()
        self.license_page()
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
