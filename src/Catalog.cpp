#include "Catalog.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <variant>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
using P = CatalogPage;
using K = PieceKind;
namespace fs = std::filesystem;

constexpr CatalogEntry Part(P page, K kind, std::string_view group, std::string_view title, std::string_view detail) {
    return {page, title, detail, group, {}, kind};
}
constexpr CatalogEntry ChipEntry(P page, std::string_view name, std::string_view group, std::string_view title, std::string_view detail) {
    return {page, title, detail, group, name, {}};
}
constexpr CatalogEntry Example(std::string_view name, std::string_view group, std::string_view title, std::string_view detail) {
    return {P::Examples, title, detail, group, name, {}};
}

constexpr std::array entries{
    Part(P::Basic, K::Power, "INPUT", "Switch", "Click to hold a signal high or low."),
    Part(P::Basic, K::Lamp, "OUTPUT", "Lamp", "Lights up when its input is high."),
    Part(P::Basic, K::Button, "INPUT", "Button", "Press for one pulse. Hold for a longer signal."),
    Part(P::Basic, K::Clock, "TIMING", "Clock", "Repeat pulses. Right-click to change the rate."),
    Part(P::Basic, K::And, "GATE", "AND", "High when every input is high."),
    Part(P::Basic, K::Or, "GATE", "OR", "High when at least one input is high."),
    Part(P::Basic, K::Not, "GATE", "NOT", "Invert one signal. A low input gives a high output."),
    Part(P::Basic, K::Xor, "GATE", "XOR", "With two inputs, high when they differ."),
    Part(P::Basic, K::Nand, "GATE", "NAND", "Low only when every input is high."),
    Part(P::Basic, K::Nor, "GATE", "NOR", "High only when every input is low."),
    Part(P::Basic, K::Xnor, "GATE", "XNOR", "With two inputs, high when they match."),
    Part(P::Basic, K::Buf, "GATE", "Buffer", "Copy a bit through one logic stage."),
    Part(P::Basic, K::In, "PORT", "Input port", "A chip input. Click to toggle it when unwired."),
    Part(P::Basic, K::Out, "PORT", "Output port", "A chip output. Also works as a signal indicator."),
    ChipEntry(P::Basic, "half adder", "MATH", "Half adder", "Add A and B to get a sum bit and a carry."),
    ChipEntry(P::Basic, "full adder", "MATH", "Full adder", "Add A, B and the carry from a previous stage."),
    ChipEntry(P::Basic, "d latch", "MEMORY", "D latch", "Enable E to follow D. Disable E to hold one bit."),
    ChipEntry(P::Basic, "dff", "MEMORY", "D flip-flop", "Capture D on a rising CLK. CLR clears Q."),

    ChipEntry(P::Intermediate, "sr latch", "MEMORY", "SR latch", "Set or reset a bit with two cross-coupled NORs."),
    ChipEntry(P::Intermediate, "t flip-flop", "MEMORY", "T flip-flop", "Toggle Q on each rising edge while T is high."),
    ChipEntry(P::Intermediate, "jk flip-flop", "MEMORY", "JK flip-flop", "Hold, set, reset or toggle on a rising edge."),
    ChipEntry(P::Intermediate, "counter 4", "TIMING", "4-bit counter", "Count 0 through 15. CLR returns to zero."),
    ChipEntry(P::Intermediate, "register 4", "MEMORY", "4-bit register", "Capture four bits together on a rising CLK."),
    ChipEntry(P::Intermediate, "load register 4", "MEMORY", "4-bit register with load", "LOAD selects new data or feedback from Q."),
    ChipEntry(P::Intermediate, "register 8", "MEMORY", "8-bit register", "Store a byte with a shared clock and clear."),
    ChipEntry(P::Advanced, "register 32", "MEMORY", "32-bit register", "Four byte registers on a single clock."),
    ChipEntry(P::Intermediate, "shift register 8", "MEMORY", "8-bit shift register", "Shift SI into Q0 on each rising edge."),
    ChipEntry(P::Intermediate, "ram 4x4", "MEMORY", "RAM · 4 × 4 bits", "Read by address. Write a word with WE and CLK."),
    ChipEntry(P::Intermediate, "rom 4x4", "MEMORY", "ROM · 4 × 4 bits", "Four fixed words encoded in the gate wiring."),
    ChipEntry(P::Intermediate, "decoder 2 to 4", "ROUTING", "2-to-4 decoder", "Turn a two-bit address into one active line."),
    ChipEntry(P::Intermediate, "mux 2", "ROUTING", "2-to-1 multiplexer", "S selects A when low and B when high."),
    ChipEntry(P::Intermediate, "mux 4", "ROUTING", "4-to-1 multiplexer", "S1 and S0 select one of four data bits."),
    ChipEntry(P::Intermediate, "demux 2", "ROUTING", "1-to-2 demultiplexer", "Send D to Y0 or Y1 using select S."),
    ChipEntry(P::Intermediate, "compare 1", "MATH", "1-bit comparator", "Compare A with B using LT, EQ and GT."),
    ChipEntry(P::Intermediate, "half subtractor", "MATH", "Half subtractor", "Subtract B from A and expose the borrow."),
    ChipEntry(P::Intermediate, "full subtractor", "MATH", "Full subtractor", "Subtract B and a borrow from A."),
    ChipEntry(P::Intermediate, "add sub 4", "MATH", "4-bit adder / subtractor", "SUB selects A + B or A − B, modulo 16."),
    ChipEntry(P::Intermediate, "adder 4", "MATH", "4-bit adder", "Chain four full adders with a carry input."),
    ChipEntry(P::Intermediate, "adder 8", "MATH", "8-bit adder", "Add two bytes. Cout holds the ninth bit."),
    ChipEntry(P::Advanced, "adder 16", "MATH", "16-bit adder", "Follow a carry across two byte adders."),
    ChipEntry(P::Advanced, "adder 32", "MATH", "32-bit adder", "Two 16-bit stages with a shared carry path."),
    Part(P::Intermediate, K::Relay, "ROUTING", "Relay", "Pass a signal through a routing point."),
    Part(P::Intermediate, K::Splitter, "ROUTING", "Isolated crossing", "Route two independent signals through one point."),
    Part(P::Intermediate, K::Pack, "BUS", "Bus merger (pack)", "Collect parallel bits onto one bus. Right-click to size."),
    Part(P::Intermediate, K::Unpack, "BUS", "Bus splitter (unpack)", "Split a bus back into individual bits."),
    Part(P::Intermediate, K::Probe, "OUTPUT", "Logic probe", "Plot the last 240 steps on up to eight channels."),
    Part(P::Intermediate, K::Keypad, "INPUT", "Decimal keypad", "Select a digit to activate one of ten lines."),
    Part(P::Advanced, K::Pinpad, "INPUT", "Pinpad", "Queue digit pulses with OK and clear controls."),
    ChipEntry(P::Intermediate, "encoder 10 to 4", "CODEC", "Decimal encoder", "Encode one active key as four binary bits."),
    ChipEntry(P::Intermediate, "bcd to 7 segment", "CODEC", "BCD decoder", "Convert a decimal digit to segments a through g."),
    Part(P::Intermediate, K::Display, "OUTPUT", "7-segment display", "Drive the seven strokes of a digit directly."),
    Part(P::Advanced, K::Display8, "OUTPUT", "Numeric display", "Show 1–12 digits with seven inputs per digit."),

#include "ExtendedCatalog.inc"

    Example("first light", "01", "First light", "Switch B on. Can the lamp stay on without A?"),
    Example("truth tables", "02", "Compare three gates", "Try all four A and B pairs. Compare OR and XOR."),
    Example("add two bits", "03", "Add two bits", "Read Carry and Sum. Double-click the half adder."),
    Example("hold a bit", "04", "Hold a bit", "Turn E on, set D, then turn E off and change D."),
    Example("count pulses", "05", "Capture and count", "Clear with CLR, set D and pulse CLK. Watch the probe."),
    Example("bus demo", "06", "Send a byte", "Toggle I0 and trace it to both banks of outputs."),
    Example("read a rom", "07", "Read a ROM", "Try addresses 0–3. Read Q3 through Q0 as a word."),
    Example("address memory", "08", "Write to RAM", "Clear, enable WE and pulse CLK to store 5 at address 0."),
    Example("adder 8 demo", "09", "Add two bytes", "Change an input bit and trace the carry to Cout."),
    Example("keypad to display demo", "10", "From key to digit", "Pick a digit. Follow its four bits into the decoder."),
    Example("modular calculator", "11", "Modular calculator", "AC, 12, OK, 3, OK, compute. Try SUB for subtraction."),
    CatalogEntry{P::Examples, "Run a 4-bit CPU", "Pulse CLK for each instruction. Watch A and PC.", "12", "teaching cpu", {}, true},
    CatalogEntry{P::Examples, "Pause a pipeline", "Track two stages. Try WAIT, HAZ and REDIR.", "13", "pipeline lab", {}, true},
    Example("8-bit cpu", "14", "Program an 8-bit CPU", "P edits the ROM. Pulse CLK. Try IRQ0 and WAIT."),
};

constexpr std::array tabs{P::Basic, P::Intermediate, P::Advanced, P::Examples};
constexpr auto practiceBoards = [] {
    auto result = entries;
    for (auto& e : result) e.practice = true;
    return result;
}();
constexpr std::array titles{"Basic", "Intermediate", "Advanced", "Examples"};
constexpr std::array topicTitles{"All", "Fetch", "Decode", "Control", "Flow", "Pipeline", "Systems"};
constexpr std::array topicGroups{"", "FETCH", "DECODE", "CONTROL", "FLOW", "PIPELINE", "SYSTEM"};
static_assert(topicTitles.size() == topicGroups.size());
constexpr pxColorRgba ink{225, 234, 241}, muted{158, 179, 195}, accent{101, 221, 193};
constexpr pxColorRgba card{27, 39, 54}, raised{36, 57, 73};
constexpr std::string_view font = "assets/inter-regular.ttf";

fs::path FindRoot(fs::path folder) {
    std::error_code error;
    while (!folder.empty()) {
        if (fs::is_regular_file(folder / "LogicSandbox.pixie", error) &&
            fs::is_directory(folder / "starter", error)) return folder / "starter";
        if (folder == folder.parent_path()) break;
        folder = folder.parent_path();
    }
    return {};
}

// Match the player's folder discovery even if a shortcut or an editor has a different working directory.
fs::path LocateCatalog() {
#ifdef _WIN32
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&entries), &module)) {
        std::wstring file(32768, L'\0');
        const auto count = GetModuleFileNameW(module, file.data(), static_cast<DWORD>(file.size()));
        if (count && count < file.size()) {
            file.resize(count);
            auto found = FindRoot(fs::path(file).parent_path());
            if (!found.empty()) return found;
        }
    }
#endif
    std::error_code error;
    return FindRoot(fs::current_path(error));
}

std::string Lower(std::string_view text) {
    std::string result(text);
    for (char& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return result;
}

void Fill(pixie::ScreenCanvas& screen, pxRect r, pxColorRgba color) {
    screen.Rect({r.x, r.y}, {r.width, r.height}, color);
}

void Text(pixie::ScreenCanvas& screen, std::string_view text, double x, double y, double size, pxColorRgba color, double width) {
    const pixie::TextStyle style{font, size, color};
    if (screen.MeasureText(text, style).x <= width) {
        screen.Text(text, {x, y}, style);
        return;
    }
    while (!text.empty() && screen.MeasureText(text, style).x > width - 14) {
        auto end = text.size() - 1;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
        text = text.substr(0, end);
    }
    if (!text.empty()) screen.Text(std::string(text) + "...", {x, y}, style);
}
}

std::span<const CatalogEntry> CatalogEntries() { return entries; }

const CatalogEntry* PracticeFor(const CatalogEntry& part) {
    if (part.Example() || (part.primitive && !IsGate(*part.primitive))) return nullptr;
    for (const auto& board : practiceBoards)
        if (board.title == part.title && board.page == part.page) return &board;
    return nullptr;
}

const CatalogEntry* FindExample(std::string_view circuit) {
    for (const auto& entry : entries) if (entry.Example() && entry.circuit == circuit) return &entry;
    if (circuit.starts_with("try ")) {
        circuit.remove_prefix(4);
        for (const auto& entry : entries)
            if ((entry.primitive ? entry.title : entry.circuit) == circuit) return PracticeFor(entry);
    }
    return nullptr;
}

fs::path CatalogFolder() {
    static const auto folder = LocateCatalog();
    return folder;
}

fs::path CatalogEntry::File() const {
    const auto root = CatalogFolder();
    if (primitive || root.empty()) return {};
    if (Bundle()) return root / "bundles" / (Cpu8() ? "cpu8.json" : "calculator.json");
    return root / (page == P::Examples && !practice ? "circuits" : "chips") / (std::string(circuit) + ".json");
}

void CatalogBrowser::Open(CatalogPage page) {
    page_ = page;
    topic_ = 0;
    open_ = true;
    search_.clear();
    confirm_ = nullptr;
    Filter();
}

void CatalogBrowser::Close() {
    open_ = false;
    confirm_ = nullptr;
}

void CatalogBrowser::SwitchTo(CatalogPage page) {
    page_ = page;
    topic_ = 0;
    Filter();
}

void CatalogBrowser::Filter() {
    matches_.clear();
    counts_.fill(0);
    const auto term = Lower(search_);
    for (const auto& entry : entries) {
        if (entry.page == P::Advanced && topic_ && entry.group != topicGroups[topic_]) continue;
        if (term.empty() || Lower(entry.title).find(term) != std::string::npos ||
            Lower(entry.group).find(term) != std::string::npos || Lower(entry.circuit).find(term) != std::string::npos ||
            Lower(entry.detail).find(term) != std::string::npos) {
            ++counts_[static_cast<std::size_t>(entry.page)];
            if (entry.page == page_) matches_.push_back(&entry);
        }
    }
    if (!term.empty()) {
        const auto score = [&](const CatalogEntry* entry) {
            const auto title = Lower(entry->title);
            const auto name = Lower(entry->circuit);
            if (title == term || name == term) return 0;
            if (title.starts_with(term) || name.starts_with(term)) return 1;
            if (title.find(term) != std::string::npos || name.find(term) != std::string::npos) return 2;
            return 3;
        };
        std::stable_sort(matches_.begin(), matches_.end(), [&](const auto* a, const auto* b) { return score(a) < score(b); });
    }
    selected_ = first_ = 0;
    scroll_ = 0;
}

pxRect CatalogBrowser::Bounds() const {
    const auto width = std::clamp(size_.width - 24.0, 280.0, 940.0);
    const auto height = std::clamp(size_.height - 24.0, 240.0, 728.0);
    return {(size_.width - width) * 0.5, (size_.height - height) * 0.5, width, height};
}

std::size_t CatalogBrowser::Columns() const { return Bounds().width >= 710 ? 2u : 1u; }

double CatalogBrowser::RowHeight() const {
    return page_ == P::Examples ? std::clamp((Bounds().height - 160) / 6, 58.0, 70.0) : 70.0;
}

std::size_t CatalogBrowser::Capacity() const {
    return Columns() * static_cast<std::size_t>(std::max(1.0, std::floor((Bounds().height - 160 - TopicHeight()) / RowHeight() + 1e-6)));
}

void CatalogBrowser::SetViewport(pixie::FramebufferSize size) {
    if (size.width == size_.width && size.height == size_.height) return;
    size_ = size;
    if (topic_ && !TopicHeight()) {
        topic_ = 0;
        Filter();
    }
    Select(selected_);
}

double CatalogBrowser::TopicHeight() const {
    const auto r = Bounds();
    return page_ == P::Advanced && r.width >= 520 && r.height >= 290 ? 38.0 : 0.0;
}

std::optional<pxRect> CatalogBrowser::TopicRect(std::size_t topic) const {
    if (!TopicHeight() || topic >= topicTitles.size()) return {};
    const auto r = Bounds();
    const auto pitch = (r.width - 32) / topicTitles.size();
    return pxRect(r.x + 18 + topic * pitch, r.y + 99, pitch - 4, 29);
}

pxRect CatalogBrowser::TabRect(P page) const {
    const auto r = Bounds();
    const double width = (r.width - 54) / 4;
    return {r.x + 18 + static_cast<int>(page) * (width + 6), r.y + 56, width, 34};
}

pxRect CatalogBrowser::Cell(std::size_t slot) const {
    const auto r = Bounds();
    const auto row = RowHeight();
    const double pitch = (r.width - 28) / static_cast<double>(Columns());
    return {r.x + 18 + static_cast<double>(slot % Columns()) * pitch,
        r.y + 102 + TopicHeight() + static_cast<double>(slot / Columns()) * row, pitch - 8, row - 6};
}

pxRect CatalogBrowser::PageRect(int direction) const {
    const auto r = Bounds();
    return {r.x + r.width - (direction < 0 ? 160 : 86), r.y + r.height - 44, 68, 29};
}

pxRect CatalogBrowser::CloseRect() const {
    const auto r = Bounds();
    return {r.x + r.width - 52, r.y + 13, 34, 32};
}

pxRect CatalogBrowser::ConfirmRect(bool accept) const {
    const auto r = Bounds();
    const double w = std::min(170.0, r.width * 0.42);
    return {r.x + r.width * 0.5 + (accept ? 6 : -w - 6), r.y + r.height * 0.5 + 35, w, 34};
}

std::optional<pxRect> CatalogBrowser::EntryRect(const CatalogEntry& entry) const {
    for (std::size_t i = first_; i < std::min(matches_.size(), first_ + Capacity()); ++i)
        if (matches_[i] == &entry) return Cell(i - first_);
    return {};
}

std::optional<pxRect> CatalogBrowser::TryRect(const CatalogEntry& entry) const {
    if (!PracticeFor(entry)) return {};
    const auto cell = EntryRect(entry);
    if (!cell) return {};
    return pxRect(cell->x + cell->width - 56, cell->y + 6, 46, 25);
}

void CatalogBrowser::Select(std::size_t index) {
    selected_ = matches_.empty() ? 0 : std::min(index, matches_.size() - 1);
    first_ = selected_ / Capacity() * Capacity();
}

void CatalogBrowser::Jump(int direction) {
    if (direction < 0 && first_ >= Capacity()) Select(first_ - Capacity());
    if (direction > 0 && first_ + Capacity() < matches_.size()) Select(first_ + Capacity());
}

const CatalogEntry* CatalogBrowser::Activate(const CatalogEntry& entry, bool hasCircuit) {
    if (entry.Example() && hasCircuit) {
        confirm_ = &entry;
        return nullptr;
    }
    Close();
    return &entry;
}

const CatalogEntry* CatalogBrowser::Update(const pixie::Input& input, bool hasCircuit) {
    if (!open_) return nullptr;
    using Key = pixie::Key;
    cursor_ = input.Cursor();
    const bool click = input.WasPressed(pixie::MouseButton::Left);
    const bool escape = input.WasPressed(Key::Escape) || input.WasPressed(pixie::MouseButton::Right);
    const bool enter = input.WasPressed(Key::Enter) || input.WasPressed(Key::KeypadEnter);
    if (confirm_) {
        if (escape || (click && !ConfirmRect(true).Contains(cursor_))) confirm_ = nullptr;
        else if (click || enter) {
            const auto* entry = confirm_;
            Close();
            return entry;
        }
        return nullptr;
    }
    if (escape || (click && (!Bounds().Contains(cursor_) || CloseRect().Contains(cursor_)))) {
        Close();
        return nullptr;
    }
    if (input.WasPressed(Key::Tab)) {
        const bool backwards = input.IsDown(Key::LeftShift) || input.IsDown(Key::RightShift);
        SwitchTo(tabs[(static_cast<std::size_t>(page_) + (backwards ? tabs.size() - 1 : 1)) % tabs.size()]);
        return nullptr;
    }
    if (click) {
        for (auto page : tabs) if (TabRect(page).Contains(cursor_)) { SwitchTo(page); return nullptr; }
        for (std::size_t i = 0; i < topicTitles.size(); ++i) {
            if (const auto box = TopicRect(i); box && box->Contains(cursor_)) {
                topic_ = i;
                Filter();
                return nullptr;
            }
        }
        for (std::size_t i = first_; i < std::min(matches_.size(), first_ + Capacity()); ++i) {
            if (!Cell(i - first_).Contains(cursor_)) continue;
            Select(i);
            if (const auto test = TryRect(*matches_[i]); test && test->Contains(cursor_))
                return Activate(*PracticeFor(*matches_[i]), hasCircuit);
            return Activate(*matches_[i], hasCircuit);
        }
        if (PageRect(-1).Contains(cursor_)) Jump(-1);
        if (PageRect(1).Contains(cursor_)) Jump(1);
    }

    const auto before = search_;
    if (input.WasPressed(Key::Backspace) && !search_.empty()) search_.pop_back();
    if (input.WasPressed(Key::Delete)) {
        search_.clear();
        topic_ = 0;
        Filter();
    }
    for (const auto& event : input.Events()) {
        const auto* typed = std::get_if<pixie::TextInputEvent>(&event);
        if (typed && typed->codepoint >= 32 && typed->codepoint < 127 && search_.size() < 32)
            search_.push_back(static_cast<char>(typed->codepoint));
    }
    if (search_ != before) Filter();
    scroll_ += std::clamp(input.Scroll().y, -1.0, 1.0);
    if (scroll_ >= 1 || scroll_ <= -1) {
        Jump(scroll_ > 0 ? -1 : 1);
        scroll_ = 0;
    }
    if (input.WasPressed(Key::PageDown)) Jump(1);
    if (input.WasPressed(Key::PageUp)) Jump(-1);
    if (input.WasPressed(Key::Home)) Select(0);
    if (input.WasPressed(Key::End)) Select(matches_.size());
    if (input.WasPressed(Key::Left) && selected_ > 0) Select(selected_ - 1);
    if (input.WasPressed(Key::Right)) Select(selected_ + 1);
    if (input.WasPressed(Key::Up) && selected_ >= Columns()) Select(selected_ - Columns());
    if (input.WasPressed(Key::Down)) Select(selected_ + Columns());
    if (enter && !matches_.empty()) {
        const auto& selected = *matches_[selected_];
        if (input.IsDown(Key::LeftShift) || input.IsDown(Key::RightShift))
            if (const auto* board = PracticeFor(selected)) return Activate(*board, hasCircuit);
        return Activate(selected, hasCircuit);
    }
    return nullptr;
}

void CatalogBrowser::Draw(pixie::ScreenCanvas& screen) {
    SetViewport({static_cast<int>(screen.Size().x), static_cast<int>(screen.Size().y)});
    const auto r = Bounds();
    screen.Rect({0, 0}, screen.Size(), {5, 9, 16, 210});
    const auto button = [&](pxRect box, std::string_view label, bool active, bool enabled = true) {
        const bool hot = enabled && box.Contains(cursor_);
        Fill(screen, box, active ? pxColorRgba(33, 82, 77) : hot ? raised : card);
        const pixie::TextStyle style{font, 13, !enabled ? pxColorRgba(83, 99, 114) : active ? accent : ink};
        const auto size = screen.MeasureText(label, style);
        screen.Text(label, {box.x + (box.width - size.x) * 0.5, box.y + (box.height - size.y) * 0.5}, style);
    };
    if (confirm_) {
        const double w = std::min(500.0, r.width);
        const auto left = r.x + (r.width - w) * 0.5, y = r.y + r.height * 0.5;
        Fill(screen, {left, y - 94, w, 188}, card);
        Fill(screen, {left, y - 94, w, 3}, accent);
        Text(screen, std::format("Open {}?", confirm_->title), left + 20, y - 73, 19, ink, w - 40);
        Text(screen, "This replaces the current circuit. Save first to keep your work.", left + 20, y - 32, 13, muted, w - 40);
        Text(screen, "You can undo the import with Ctrl+Z.", left + 20, y - 10, 13, muted, w - 40);
        button(ConfirmRect(false), "Cancel", false);
        button(ConfirmRect(true), "Open example", true);
        return;
    }

    Fill(screen, r, {15, 23, 34});
    Fill(screen, {r.x, r.y, r.width, 2}, accent);
    Text(screen, "Catalog", r.x + 18, r.y + 13, 22, ink, 116);
    const double searchWidth = std::clamp(r.width - 188.0, 90.0, 328.0);
    const double searchX = r.x + r.width - searchWidth - 60;
    Fill(screen, {searchX, r.y + 13, searchWidth, 32}, card);
    Text(screen, search_.empty() ? "Type to search all tabs" : search_ + "_", searchX + 12, r.y + 21, 13,
         search_.empty() ? muted : accent, searchWidth - 24);
    button(CloseRect(), "×", false);
    for (auto page : tabs) {
        const auto tab = TabRect(page);
        const auto index = static_cast<std::size_t>(page);
        const auto label = tab.width >= 135 ? std::format("{}  ·  {}", titles[index], counts_[index])
                                           : std::string(titles[index]);
        button(tab, label, page == page_);
        if (page == page_) Fill(screen, {tab.x, tab.y + tab.height - 2, tab.width, 2}, accent);
    }
    for (std::size_t i = 0; i < topicTitles.size(); ++i) {
        if (const auto box = TopicRect(i)) button(*box, topicTitles[i], topic_ == i);
    }
    for (std::size_t i = first_; i < std::min(matches_.size(), first_ + Capacity()); ++i) {
        const auto cell = Cell(i - first_);
        const auto& entry = *matches_[i];
        const bool hot = cell.Contains(cursor_);
        const auto color = entry.Example() ? pxColorRgba(253, 204, 118) : entry.primitive ? accent : pxColorRgba(148, 192, 253);
        Fill(screen, cell, hot || i == selected_ ? raised : card);
        if (hot || i == selected_) Fill(screen, {cell.x, cell.y, 3, cell.height}, color);
        const double inset = (cell.height - 64) / 2;
        const auto test = TryRect(entry);
        const double reserve = test ? 55 : 0;
        const auto tag = entry.Example() ? std::format("LAB {}", entry.group) : std::string(entry.group);
        const auto width = screen.MeasureText(tag, {font, 10, color}).x;
        const bool showTag = cell.width >= 370 || !test;
        Text(screen, entry.title, cell.x + 13, cell.y + 10 + inset, 15, ink,
             cell.width - 28 - reserve - (showTag ? width + 8 : 0));
        if (showTag) Text(screen, tag, cell.x + cell.width - width - 12 - reserve, cell.y + 13 + inset, 10, color, 72);
        if (test) button(*test, "Try", true);
        Text(screen, entry.detail, cell.x + 13, cell.y + 36 + inset, 12, muted, cell.width - 26);
    }
    if (matches_.empty()) {
        const bool elsewhere = std::any_of(counts_.begin(), counts_.end(), [](auto count) { return count > 0; });
        Text(screen, topic_ ? "Choose All to search every category, or press Delete to reset."
                            : elsewhere ? "Try another tab with matches, or press Delete to clear the search."
                                        : "No matches. Press Delete to clear the search.",
             r.x + 24, r.y + 124 + TopicHeight(), 14, muted, r.width - 48);
    }
    const auto end = std::min(matches_.size(), first_ + Capacity());
    const auto range = std::format("{}–{} of {}", matches_.empty() ? 0 : first_ + 1, end, matches_.size());
    Text(screen, range, r.x + 18, r.y + r.height - 37, 12, ink, 104);
    if (r.width > 520) {
        const auto help = page_ == P::Examples ? "Open a working circuit  ·  Wheel to browse  ·  Esc to close"
            : "Click to place  ·  Try or Shift+Enter to test  ·  Wheel to browse";
        Text(screen, help, r.x + 130, r.y + r.height - 37, 12, muted, r.width - 302);
    }
    button(PageRect(-1), "Prev", false, first_ != 0);
    button(PageRect(1), "Next", false, end < matches_.size());
}
