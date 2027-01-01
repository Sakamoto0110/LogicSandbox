#include "ProgramEditor.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <optional>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace cpu8 {
namespace {
constexpr double cell = 8.6, pitch = 22;
using Key = pixie::Key;
struct Layout {
    pxRect box;
    double left, right, top, source, triad, bits, guide;
    int rows, columns;
    bool wide, showBits;
    explicit Layout(pxVec2 size) {
        const auto w = std::min(1110., size.x - 24), h = std::min(750., size.y - 24);
        box = {(size.x-w)*0.5, (size.y-h)*0.5, w, h};
        left = box.x + 22;
        right = box.x + w - 22;
        wide = w >= 855;
        guide = wide ? right-286 : right;
        showBits = w >= 610;
        bits = guide - (showBits ? 148 : 0);
        triad = bits - 58;
        top = box.y + 125;
        source = left + 77;
        columns = std::max(1, static_cast<int>((triad - source - 12) / cell));
        rows = std::max(1, static_cast<int>((h-215) / pitch));
    }
};

// Clipboard access is restricted to explicit editor copy, cut and paste commands.
#ifdef _WIN32
struct Clipboard {
    bool ok = OpenClipboard(GetActiveWindow()) != 0;
    ~Clipboard() { if (ok) CloseClipboard(); }
};
#endif
std::optional<std::string> ReadClipboard() {
#ifdef _WIN32
    Clipboard clipboard;
    if (!clipboard.ok) return {};
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    if (!memory) return {};
    auto* text = static_cast<const wchar_t*>(GlobalLock(memory));
    if (!text) return {};
    const auto limit = std::min<std::size_t>(MaxSource*2 + 1, GlobalSize(memory) / sizeof(wchar_t));
    std::string result;
    bool comment = false, valid = false;
    for (std::size_t i = 0; i < limit; ++i) {
        const auto c = text[i];
        if (!c) { valid = true; break; }
        if (c == '\r') continue;
        if (c == '\n') comment = false;
        if (c == '#' || c == ';') comment = true;
        if (c == '\t') result += "    ";
        else if (c == '\n' || (c >= 32 && c < 127)) result += static_cast<char>(c);
        else if (comment) result += '?';
        else break;
    }
    GlobalUnlock(memory);
    if (valid) return result;
#endif
    return {};
}
bool CopyText(std::string_view input) {
#ifdef _WIN32
    std::wstring text;
    for (char c : input) {
        if (c == '\n') text += L'\r';
        text += static_cast<wchar_t>(c);
    }
    Clipboard clipboard;
    if (!clipboard.ok) return false;
    const auto bytes = (text.size()+1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    auto* target = GlobalLock(memory);
    if (target) {
        std::memcpy(target, text.c_str(), bytes);
        GlobalUnlock(memory);
        if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory)) return true;
    }
    GlobalFree(memory);
#else
    (void)input;
#endif
    return false;
}
}

void ProgramEditor::Open(std::string_view source) {
    open_ = true;
    source_ = source;
    note_.clear();
    undo_.clear();
    redo_.clear();
    anchor_ = cursor_ = 0;
    first_ = left_ = 0;
    dragging_ = false;
    Refresh();
    for (std::size_t i = 0; i < image_.listing.size(); ++i) {
        const auto& line = image_.listing[i];
        if (!line.control && line.address == 0) {
            cursor_ = anchor_ = End(i);
            break;
        }
    }
}

void ProgramEditor::Refresh() {
    starts_ = {0};
    for (std::size_t i = 0; i < source_.size(); ++i)
        if (source_[i] == '\n') starts_.push_back(i+1);
    image_ = Assemble(source_);
}
std::size_t ProgramEditor::Row() const {
    return static_cast<std::size_t>(std::upper_bound(starts_.begin(), starts_.end(), cursor_) - starts_.begin() - 1);
}
std::size_t ProgramEditor::End(std::size_t row) const {
    return row+1 == starts_.size() ? source_.size() : starts_[row+1]-1;
}

void ProgramEditor::Replace(std::string_view text) {
    const auto start = std::min(anchor_, cursor_), last = std::max(anchor_, cursor_);
    if (source_.size() - (last-start) + text.size() > MaxSource) { note_ = "Use at most 16 KiB."; return; }
    auto next = source_;
    next.replace(start, last-start, text);
    if (std::count(next.begin(), next.end(), '\n') >= static_cast<int>(MaxLines)) {
        note_ = "Use at most 512 lines.";
        return;
    }
    if (undo_.size() >= 100) undo_.erase(undo_.begin());
    undo_.push_back({source_, cursor_, anchor_});
    redo_.clear();
    note_.clear();
    anchor_ = cursor_ = start + text.size();
    source_ = std::move(next);
    Refresh();
}

void ProgramEditor::Restore(bool redo) {
    auto& from = redo ? redo_ : undo_;
    if (from.empty()) return;
    (redo ? undo_ : redo_).push_back({source_, cursor_, anchor_});
    const auto& state = from.back();
    source_ = state.source;
    cursor_ = state.cursor;
    anchor_ = state.anchor;
    from.pop_back();
    note_.clear();
    Refresh();
}

void ProgramEditor::Reveal(pxVec2 size) {
    const Layout l(size);
    const auto row = static_cast<int>(Row());
    first_ = std::clamp(first_, row-l.rows+1, row);
    const int col = static_cast<int>(cursor_ - starts_[row]);
    left_ = std::clamp(left_, col-l.columns+1, col);
}

pxRect ProgramEditor::Button(pxVec2 size, int index) {
    const Layout l(size);
    const double bottom = l.box.y+l.box.height;
    if (index == 0) return {l.right-154, bottom-58, 154, 38};
    if (index == 1) return {l.right-250, bottom-58, 86, 38};
    const double w = std::min(108., (l.box.width-60)/4);
    return {l.left+(w+6)*(index-2), l.box.y+56, w, 29};
}

bool ProgramEditor::Update(const pixie::Input& input, pxVec2 size) {
    const Layout l(size);
    mouse_ = input.Cursor();
    const auto load = [&]() {
        if (image_) return true;
        cursor_ = anchor_ = starts_[std::min(starts_.size()-1, static_cast<std::size_t>(image_.errorLine))];
        Reveal(size);
        return false;
    };
    if (input.WasPressed(Key::Escape)) { Close(); return false; }
    const int maximum = std::max(0, static_cast<int>(starts_.size())-l.rows);
    if (input.Scroll().y) first_ = std::clamp(first_ - static_cast<int>(input.Scroll().y*3), 0, maximum);
    const bool shiftDown = input.IsDown(Key::LeftShift) || input.IsDown(Key::RightShift);
    const bool ctrlDown = input.IsDown(Key::LeftControl) || input.IsDown(Key::RightControl);
    const bool click = input.WasPressed(pixie::MouseButton::Left);
    if (click) {
        if (Button(size, 0).Contains(mouse_)) return load();
        if (Button(size, 1).Contains(mouse_)) { Close(); return false; }
        constexpr std::array examples{FirstProgram, InterruptProgram, CustomProgram, std::string_view{}};
        for (int i = 0; i < 4; ++i) {
            if (!Button(size, i+2).Contains(mouse_)) continue;
            anchor_ = 0;
            cursor_ = source_.size();
            Replace(examples[i]);
            anchor_ = cursor_ = 0;
            first_ = left_ = 0;
            return false;
        }
        dragging_ = mouse_.x >= l.left && mouse_.x < l.guide && mouse_.y >= l.top &&
            mouse_.y <= l.top + pitch*l.rows;
    }
    if (dragging_) {
        const auto y = static_cast<int>(std::floor((mouse_.y-l.top)/pitch)) + first_;
        const auto line = std::clamp(y, 0, static_cast<int>(starts_.size())-1);
        const auto col = std::max(0, left_ + static_cast<int>(std::round((mouse_.x-l.source)/cell)));
        cursor_ = std::min(End(line), starts_[line]+col);
        if (click && !shiftDown) anchor_ = cursor_;
        Reveal(size);
        if (!input.IsDown(pixie::MouseButton::Left)) dragging_ = false;
    }
    for (const auto& item : input.Events()) {
        if (const auto* typed = std::get_if<pixie::TextInputEvent>(&item)) {
            if (!ctrlDown && typed->codepoint >= 32 && typed->codepoint < 127) {
                Replace(std::string(1, static_cast<char>(typed->codepoint)));
                Reveal(size);
            }
            continue;
        }
        const auto* event = std::get_if<pixie::KeyEvent>(&item);
        if (!event || event->Released()) continue;
        const auto key = event->key;
        const bool shift = shiftDown || pixie::HasModifier(event->modifiers, pixie::InputModifiers::Shift);
        const bool control = ctrlDown || pixie::HasModifier(event->modifiers, pixie::InputModifiers::Control);
        const auto row = Row(), col = cursor_-starts_[row];
        auto move = [&](std::size_t pos) { cursor_ = pos; if (!shift) anchor_ = cursor_; };
        if (control && (key == Key::Enter || key == Key::KeypadEnter)) return load();
        if (control && key == Key::A) { anchor_ = 0; cursor_ = source_.size(); }
        else if (control && (key == Key::Z || key == Key::Y)) Restore(key == Key::Y || shift);
        else if (control && key == Key::V) {
            const auto pasted = ReadClipboard();
            if (pasted) Replace(*pasted);
            else note_ = "Paste plain ASCII assembly text.";
        } else if (control && (key == Key::C || key == Key::X)) {
            const auto start = std::min(anchor_, cursor_), last = std::max(anchor_, cursor_);
            const auto selection = start == last ? source_ : source_.substr(start, last-start);
            if (!CopyText(selection)) note_ = "Clipboard unavailable.";
            else if (key == Key::X && start != last) Replace("");
            else note_ = start == last ? "Program copied." : "Selection copied.";
        } else if (key == Key::Left) move(!shift && anchor_ != cursor_ ? std::min(anchor_, cursor_) : cursor_ - (cursor_ > 0));
        else if (key == Key::Right) move(!shift && anchor_ != cursor_ ? std::max(anchor_, cursor_) : std::min(cursor_+1, source_.size()));
        else if (key == Key::Home) move(control ? 0 : starts_[row]);
        else if (key == Key::End) move(control ? source_.size() : End(row));
        else if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown) {
            int delta = (key == Key::PageDown || key == Key::PageUp) ? l.rows : 1;
            if (key == Key::Up || key == Key::PageUp) delta = -delta;
            const auto next = std::clamp(static_cast<int>(row)+delta, 0, static_cast<int>(starts_.size())-1);
            move(std::min(starts_[next]+col, End(next)));
        } else if (key == Key::Backspace || key == Key::Delete) {
            if (anchor_ == cursor_) {
                if (key == Key::Backspace && cursor_) --anchor_;
                if (key == Key::Delete && cursor_ < source_.size()) ++anchor_;
            }
            if (anchor_ != cursor_) Replace("");
        } else if (key == Key::Enter || key == Key::KeypadEnter) Replace("\n");
        else if (key == Key::Tab) Replace("    ");
        Reveal(size);
    }
    return false;
}

void ProgramEditor::Draw(pixie::ScreenCanvas& screen) const {
    const auto size = screen.Size();
    const Layout l(size);
    constexpr pxColorRgba ink{224,234,242}, dim{157,179,199}, mint{111,230,203}, gold{255,210,114},
        muted{105,134,159}, violet{192,172,251}, error{255,142,126}, surface{20,31,46}, border{51,73,91};
    auto rect = [&](pxRect box, pxColorRgba color) { screen.Rect({box.x, box.y}, {box.width, box.height}, color); };
    auto label = [&](std::string_view value, double x, double y, double points, pxColorRgba color, double max = 0) {
        pixie::TextStyle style{"assets/inter-regular.ttf", points, color};
        if (max > 0 && screen.MeasureText(value, style).x > max) {
            while (!value.empty() && screen.MeasureText(value, style).x > max-12) value.remove_suffix(1);
            screen.Text(std::string(value) + "...", {x,y}, style);
        } else screen.Text(value, {x,y}, style);
    };
    auto fixed = [&](std::string_view value, double x, double y, pxColorRgba color, double step = cell) {
        for (const char c : value) {
            if (c != ' ') {
                const std::string glyph(1,c);
                const pixie::TextStyle style{"assets/inter-regular.ttf", 13, color};
                const double width = screen.MeasureText(glyph, style).x;
                screen.Text(glyph, {x+(step-width)*0.5, y}, style);
            }
            x += step;
        }
    };
    screen.FlushLayer();
    rect({0,0,size.x,size.y}, {7,11,19,235});
    rect(l.box, surface);
    rect({l.box.x,l.box.y,l.box.width,3},mint);
    const double y0 = l.box.y;
    label("Program ROM", l.left, y0+17, 22, ink);
    if (l.box.width > 650) label("8-bit CPU    /    256 words    /    15 custom instructions", l.left+176, y0+24, 13, dim);
    const auto from = std::min(cursor_, anchor_), to = std::max(cursor_,anchor_);
    const auto active = Row();
    if (l.box.width >= 775) label(std::format("Line {}   Col {}", active+1, cursor_-starts_[active]+1), l.right-114, y0+23,12,mint);
    rect({l.left, l.top-2, l.guide-l.left-8, pitch*l.rows+5}, {13,21,33});
    label("LINE", l.left+6,l.top-24,10,muted);
    label("LOC",l.left+40,l.top-24,10,dim);
    label("ASSEMBLY",l.source,l.top-24,10,dim);
    label("HEX", l.triad,l.top-24,10,dim);
    if (l.showBits) label("OP    OPERAND",l.bits,l.top-24,10,dim);
    for (int i=0; i<l.rows; ++i) {
        const auto line = static_cast<std::size_t>(first_+i);
        if (line >= starts_.size()) break;
        const double y = l.top + pitch*i;
        const bool bad = image_.errorLine == static_cast<int>(line);
        if (bad || active == line) rect({l.left,y,l.guide-l.left-8,pitch}, bad ? pxColorRgba{69,39,46} : pxColorRgba{28,56,69});
        if (active == line) rect({l.left,y,3,pitch},bad ? error : mint);
        label(std::to_string(line+1), l.left+8,y+4,11,bad ? error : muted);
        const std::size_t start = std::min(starts_[line]+left_, End(line)), last = std::min(start+l.columns,End(line));
        if (from < last && to > start) {
            const auto begin = std::max(from,start), length = std::min(to,last)-begin;
            rect({l.source+(begin-start)*cell,y+1,length*cell,pitch-2},{49,90,117});
        }
        const auto visible = std::string_view(source_).substr(start,last-start);
        const bool directive = visible.starts_with(".");
        const auto comment = visible.find_first_of(";#");
        fixed(visible.substr(0,comment),l.source,y+4,directive ? violet : ink);
        if (comment!=visible.npos) fixed(visible.substr(comment),l.source+cell*comment,y+4,muted);
        if (line == active && cursor_>=start && cursor_<=last) rect({l.source+cell*(cursor_-start)-1,y+3,1.5,16},mint);
        if (line>=image_.listing.size() || bad) continue;
        const auto& word = image_.listing[line];
        if (word.address < 0) continue;
        const auto color = word.control ? violet : mint;
        label(word.control ? std::format("U{:X}",word.address) : std::format("{:02X}",word.address),
              l.left+40,y+4,12,color);
        fixed(std::format("{:03X}",word.word),l.triad,y+4,gold,9.5);
        if (l.showBits) {
            const auto bits = Bits(word.word);
            fixed(std::string_view(bits).substr(0,4),l.bits,y+4,color);
            fixed(std::string_view(bits).substr(5),l.bits+44,y+4,dim);
        }
    }
    if (static_cast<int>(starts_.size()) > l.rows) {
        const auto unit = pitch*l.rows / static_cast<double>(starts_.size());
        rect({l.guide-11,l.top+unit*first_,3,unit*l.rows},muted);
    }
    if (l.wide) {
        const double x = l.guide+16;
        double y = l.top-25;
        auto line = [&](std::string_view text, pxColorRgba color = pxColorRgba{171,191,208}, double delta = 19) {
            if (y+18 < y0+l.box.height-75) label(text,x,y,12.5,color,268);
            y += delta;
        };
        line("READ THE WORD",mint,27);
        if (active < image_.listing.size() && image_.listing[active].address >= 0 && image_.errorLine != static_cast<int>(active)) {
            const auto& selected = image_.listing[active];
            fixed(Bits(selected.word), x, y, selected.control ? violet : gold, 12);
            y += 24;
            if (selected.control) {
                line("OUT bit + function + constant",violet);
                line(std::format("Slot {} runs as 0x{:03X}.",selected.address,selected.address),ink,30);
            } else {
                line(std::format("Opcode {:X}     Operand {}  (0x{:02X})", selected.word>>8,selected.word&255,selected.word&255), ink);
                line(std::format("0x{:02X}     {}",selected.address,Disassemble(selected.word,image_)),gold,30);
            }
        } else {
            line("Select an instruction to see its bits.",ink,24);
            line("LDI 200   =   0001 11001000",gold);
            line("One ROM address holds one word.",dim,30);
        }
        line("INSTRUCTION SET",mint,23);
        line("LDI 200   Load A with a byte",ink);
        line("ADDI   SUBI   ANDI   XORI    0..255");
        line("LD 0   /   ST 0     Read or write RAM 0..15");
        line("OUT   Copy A to the output port");
        line("JMP   JZ   JNZ   CALL    label or address");
        line("RET    IRET    NOP    HALT",dim,30);
        line("DEFINE AN INSTRUCTION",violet,22);
        line(".op TICK 1 ADD 1 OUT",ink);
        line("TICK     Add 1 and publish in one cycle.");
        line("Slots 1..15    SET ADD SUB AND XOR OR");
        line("ROL rotates left. OUT is optional.",dim,29);
        line("ADDRESSING",mint,21);
        line(".org 32    Set the next address");
        line(".vector 0 service    IRQ0 jumps to service");
        line("service:     A label names an address");
        line("Use 200, 0xC8 or 0b11001000.");
    }
    const double foot = y0+l.box.height;
    rect({l.left,foot-73,l.right-l.left,1},border);
    const std::string message = !note_.empty() ? note_ : image_ ? "Ready. Load ROM resets the CPU." :
        std::format("Line {}    {}",image_.errorLine+1,image_.error);
    if (l.box.width > 355)
        label(message,l.left,foot-58,13,image_ ? mint : error,l.box.width-306);
    if (l.box.width > 595)
        label("Ctrl+A  Select all      Ctrl+V  Paste      Ctrl+Z  Undo      Ctrl+Enter  Load",l.left,foot-34,11.5,dim,l.box.width-306);
    constexpr std::array captions{"Load ROM", "Cancel", "First sum", "Interrupts", "Custom op", "Blank"};
    for (int i=0; i<6; ++i) {
        const auto b = Button(size,i);
        const bool primary = i==0 && image_;
        rect(b,primary ? mint : b.Contains(mouse_) ? pxColorRgba{57,79,99} : pxColorRgba{36,51,69});
        const pixie::TextStyle style{"assets/inter-regular.ttf", 13, primary ? surface : i==0 ? muted : ink};
        const auto dimen = screen.MeasureText(captions[i],style);
        screen.Text(captions[i],{b.x+(b.width-dimen.x)/2,b.y+(b.height-dimen.y)/2},style);
    }
}
} // namespace cpu8
