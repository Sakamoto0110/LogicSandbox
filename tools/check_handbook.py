"""Check the handbook against the live catalog, the serialized chip wiring and lab examples.

Run after handbook.py. Requires the handbook dependencies plus pypdf.
"""
from __future__ import annotations

from collections import Counter
from pathlib import Path
import re

from pypdf import PdfReader

from handbook import INDEX_SECTIONS, OUTPUT, ROOT, circuit, index_of, lessons, processor_pages, wiring
from instructions import CONTROL_WORDS, PROGRAM


def verify(condition, message):
    if not condition:
        raise ValueError(message)


def table(visual):
    return [[cell.strip() for cell in row.strip("|").split("|")] for row in visual.splitlines()[2:]]


def check_course(course):
    # Compare the printed opcode table with the ROM generator and the hardware control word.
    codes = table(course[2][2])
    verify(len(codes) == 16, "The opcode table must have all 16 rows")
    for op, row in enumerate(codes):
        verify(int(row[0], 16) == op == int(row[2], 16) >> 4, f"Opcode mismatch in {row}")
        verify(int(row[4], 16) == CONTROL_WORDS[op], f"Control bits differ for {op:X}")

    # Independent architectural walk of the printed program, also checked at gate level in C++.
    pc = acc = link = 0
    ram, regs = [0] * 4, [0] * 4
    for i, row in enumerate(table(course[3][2]), 1):
        verify(int(row[0]) == i and int(row[1]) == pc, f"Incorrect PC before pulse {i}")
        byte = PROGRAM[pc]
        verify(int(row[2], 16) == byte, f"Incorrect ROM byte on pulse {i}")
        op, arg = divmod(byte, 16)
        pc = (pc + 1) & 15
        if op == 1:
            acc = arg
        elif op == 2:
            acc = (acc + arg) & 15
        elif op == 3:
            acc = (acc - arg) & 15
        elif op == 6:
            acc = ram[arg & 3]
        elif op == 7:
            ram[arg & 3] = acc
        elif op == 10:
            if acc:
                pc = (pc + arg) & 15
        elif op == 11:
            pc, link = arg, pc
        elif op == 12:
            pc = link
        elif op == 13:
            regs[arg >> 2] = acc
        elif op == 14 and not arg & 3:
            acc = (acc + regs[arg >> 2]) & 15
        else:
            raise ValueError(f"Unrecognized instruction in teaching trace {byte:02X}")
        verify((int(row[4]), int(row[5])) == (acc, pc), f"State mismatch at pulse {i}")
    verify(i == 17 and PROGRAM[pc] == 0xF0 and acc == 2, "Wrong final machine state")
    entries = table(course[4][2])
    verify([int(r[2], 16) for r in entries] == [0x14, 0x23, 0x72, 0x32, 0x62, 0xD8, 0xEB, 0xF0],
           "Hand-entered program differs from ProcessorHandbookExercise")
    for row in entries:
        verify(int(row[1].replace(" ", ""), 2) == int(row[2], 16), f"Wrong switch pattern in {row}")


def check_catalog(items):
    entries = "\n".join((ROOT / "src" / f).read_text(encoding="utf-8")
                        for f in ("Catalog.cpp", "ExtendedCatalog.inc"))
    matches = re.findall(r'^\s+(?:Part|ChipEntry)\(P::(\w+), [^,]+, "[^"]+", "([^"]+)"', entries, re.M)
    verify(Counter(tab for tab, _ in matches) == {"Basic": 20, "Intermediate": 55, "Advanced": 85},
           "The catalog counts have changed")
    for item in items:
        verify((item.level, item.catalog) in matches, f"Card missing for {item.title}")
    blocks = re.findall(r'ChipEntry\(P::Advanced, "([^"]+)", "(FETCH|DECODE|CONTROL|FLOW|PIPELINE)"', entries)
    verify([key for key, _ in blocks] == [x.key for x in items if x.chapter >= 7],
           "The five instruction groups do not match the handbook order")
    verify(Counter(group for _, group in blocks) ==
           {"FETCH": 8, "DECODE": 8, "CONTROL": 8, "FLOW": 11, "PIPELINE": 13},
           "Instruction component coverage changed")
    for guide in ("GUIDE.md", "COMPONENTS.md", "PROCESSOR.md", "CPU8.md", "README.md"):
        for link in re.findall(r'\]\(([^)]+)\)', (ROOT / guide).read_text(encoding="utf-8")):
            if not link.startswith(("#", "https:")):
                verify((ROOT / link.split("#")[0]).is_file(), f"Broken {guide} link to {link}")


def check_pdf(path: Path):
    items, course = lessons(), processor_pages()
    check_course(course)
    check_catalog(items)
    doc = PdfReader(path)
    pages = list(doc.pages)
    numbers = {page.indirect_reference.idnum: i for i, page in enumerate(pages, 1)}
    text, dest, sheets = {}, {}, {}
    count = 0
    for i, page in enumerate(pages, 1):
        content = page.extract_text()
        text[i] = " ".join(content.split())
        verify(len(text[i]) > 80, f"Empty page {i}")
        verify("\ufffd" not in content, f"Unreadable character on {i}")
        if i > 1:
            verify(f"{i:03} / {len(pages):03}" in text[i], f"Incorrect footer on page {i}")
        match = re.search(r"WIRING SHEETS\s+/\s+1 OF (\d+)\s*\n([^\n]+)", content)
        if match:
            sheets[match[2].strip()] = (i, int(match[1]))
        dest[i] = set()
        for ref in page.get("/Annots", []):
            annotation = ref.get_object()
            target = annotation["/Dest"][0].idnum
            verify(target in numbers, f"Invalid destination on page {i}")
            dest[i].add(numbers[target])
            count += 1

    def sheet(key):
        return sheets[key][0]

    notice = " ".join((ROOT / "LICENSE").read_text(encoding="utf-8").split())
    verify(notice in text[len(pages)] and len(pages) in dest[2], "Missing license text or contents link")
    verify(len(sheets) == 136, f"Expected 136 wiring lists, found {len(sheets)}")
    first_index = 9 + len(course)
    byte_course = processor_pages("CPU8.md")
    byte_start = first_index + len(INDEX_SECTIONS)
    verify(byte_start == 29 and byte_start in dest[2] and byte_start in dest[8], "Missing CPU8 links")
    for i, (title, intro, visual, sections, refs) in enumerate(byte_course, byte_start):
        verify(title in text[i] and intro in text[i], f"Bad CPU8 page for {title}")
        for heading, body in sections:
            verify(heading in text[i] and " ".join(body.split()) in text[i], f"Missing {heading}")
        if visual.startswith("|"):
            for row in table(visual):
                verify(all(cell in text[i] for cell in row), f"Missing row {row} on page {i}")
        verify(all(sheet(key) in dest[i] for key in refs), f"Missing CPU8 wiring link on {i}")
        verify(byte_start + (i - byte_start + 1) % len(byte_course) in dest[i], f"Missing next page on {i}")
    verify([int(r[2], 16) >> 8 for r in table(byte_course[2][2])] == list(range(16)), "Missing CPU8 opcode")
    verify([int(r[2], 16) for r in table(byte_course[3][2])] ==
           [0xa01, 0xe80, 0xf00, 0x100, 0x301, 0x40f, 0x5ff], "Unexpected CPU8 control words")
    example = (ROOT / "programs/countdown.asm").read_text(encoding="ascii").splitlines()
    verify([r[0] for r in table(byte_course[6][2])] == [line for line in example if line], "Countdown differs")
    first_build = min(n for n, body in text.items() if "BUILD 001 / " in body)
    for i, (title, intro, _, _, refs) in enumerate(course, 9):
        verify(i in dest[8] and title in text[i] and intro in text[i], f"Bad processor page for {title}")
        verify(all(sheet(key) in dest[i] for key in refs), f"Missing processor wiring link on {i}")
    for part in items:
        page = first_build + part.number - 1
        index = first_index + index_of(part.chapter)
        verify(page in dest[index] and index in dest[page], f"Missing index link for {part.title}")
        for fragment in [part.title, part.purpose, *part.steps, part.check]:
            verify(" ".join(fragment.split()) in text[page], f"Missing {part.title} text on page {page}: {fragment}")
        if part.chip:
            verify(sheet(part.key) in dest[page] and page in dest[sheet(part.key)],
                   f"Broken wiring link for {part.title}")
    assignments = 0
    for key, (first, length) in sheets.items():
        group = range(first, first + length)
        actual = Counter(re.findall(r"\S+=\S+", " ".join(text[i] for i in group)))
        expected = Counter(pin for _, _, pins in wiring(key)[1] for pin in pins.split())
        verify(actual == expected, f"Pin list mismatch in {key}: {expected-actual} / {actual-expected}")
        assignments += sum(expected.values())
        links = set.union(*(dest[i] for i in group))
        for child in circuit(key)["meta"]["uses"]:
            verify(sheet(child) in links, f"Missing {key} to {child} link")
    print(f"Checked {len(pages)} pages, {count} links, {len(items)} builds, "
          f"{len(sheets)} wiring lists and {assignments} pin assignments.")


if __name__ == "__main__":
    check_pdf(OUTPUT)
