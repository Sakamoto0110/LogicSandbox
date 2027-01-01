#include "LoadBrowser.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace {
constexpr double kTop = 124.0;
constexpr double kFooter = 38.0;
constexpr std::array kGroups{LoadGroup::Codex, LoadGroup::Circuits, LoadGroup::Devices, LoadGroup::Chips, LoadGroup::Packages};

// Truncate only the displayed label, at a UTF-8 boundary; the saved name/path remains untouched.
std::string Fit(pixie::ScreenCanvas& screen, std::string text, const pixie::TextStyle& style, double width) {
    if (screen.MeasureText(text, style).x <= width) return text;
    while (!text.empty()) {
        std::size_t end = text.size() - 1;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
        text.resize(end);
        if (screen.MeasureText(text + "...", style).x <= width) return text + "...";
    }
    return {};
}
}

LoadGroup LoadBrowser::GroupOf(const SaveInfo& save) {
    if (save.name.starts_with("codex: ")) return LoadGroup::Codex;
    return save.bundle ? LoadGroup::Packages : save.whole ? LoadGroup::Circuits
        : save.device ? LoadGroup::Devices : LoadGroup::Chips;
}

std::string_view LoadBrowser::Title(LoadGroup group) {
    switch (group) {
    case LoadGroup::Codex: return "codex";
    case LoadGroup::Circuits: return "Circuits";
    case LoadGroup::Devices: return "Devices";
    case LoadGroup::Chips: return "Chips";
    case LoadGroup::Packages: return "Portable packages";
    }
    return {};
}

std::string_view LoadBrowser::Description(LoadGroup group) {
    switch (group) {
    case LoadGroup::Codex: return "Explicitly named validation copies";
    case LoadGroup::Circuits: return "Open replaces the current circuit";
    case LoadGroup::Devices: return "Reusable designs with controls or displays";
    case LoadGroup::Chips: return "Reusable logic, with or without nested chips";
    case LoadGroup::Packages: return "Portable copies, including their dependencies";
    }
    return {};
}

void LoadBrowser::SetSaves(std::vector<SaveInfo> saves) {
    // Take ownership of this list's storage rather than copying each entry. The caller's temporary
    // list is no longer needed; the browser owns and keeps it until the catalog is refreshed.
    saves_ = std::move(saves);
    dragging_ = false;
    remainder_ = 0;
    Rebuild();
}

void LoadBrowser::Rebuild() {
    rows_.clear();
    for (const auto group : kGroups) {
        const auto count = std::count_if(saves_.begin(), saves_.end(), [group](const SaveInfo& save) { return GroupOf(save) == group; });
        if (count == 0) continue;
        rows_.push_back({group, std::nullopt});
        if (!expanded_[static_cast<std::size_t>(group)]) continue;
        for (std::size_t index = 0; index < saves_.size(); ++index) {
            if (GroupOf(saves_[index]) == group) rows_.push_back({group, index});
        }
    }
    Clamp();
}

pxRect LoadBrowser::Viewport() const {
    const double width = std::max(0.0, std::min(540.0, size_.width - 16.0));
    const double x = std::max(0.0, std::min(103.0, size_.width - width - 8.0));
    const double top = std::min(kTop, std::max(0.0, size_.height - kFooter));
    // Leave the game's help lines visible below the browser.
    const double height = std::max(0.0, std::floor((size_.height - top - kFooter - 54.0) / kRowPitch) * kRowPitch);
    return {x, top, width, height};
}

pxRect LoadBrowser::Bounds() const {
    const auto view = Viewport();
    return {view.x, view.y, view.width, std::min(view.height + kFooter, std::max(0.0, size_.height - view.y))};
}

std::size_t LoadBrowser::VisibleRows() const { return static_cast<std::size_t>(Viewport().height / kRowPitch); }

void LoadBrowser::SetViewport(pixie::FramebufferSize size) { size_ = size; Clamp(); }

void LoadBrowser::Clamp() {
    const auto maximum = rows_.size() > VisibleRows() ? rows_.size() - VisibleRows() : 0;
    first_ = std::min(first_, maximum);
}

void LoadBrowser::Scroll(double notches) {
    remainder_ = std::clamp(remainder_ - notches * 3.0, -1000000.0, 1000000.0);
    const auto steps = static_cast<long long>(std::trunc(remainder_));
    remainder_ -= static_cast<double>(steps);
    const auto position = std::max(0LL, static_cast<long long>(first_) + steps);
    first_ = static_cast<std::size_t>(position);
    Clamp();
}

void LoadBrowser::ScrollToStart() { first_ = 0; remainder_ = 0; }
void LoadBrowser::ScrollToEnd() { first_ = rows_.size(); remainder_ = 0; Clamp(); }
void LoadBrowser::Page(int direction) {
    const auto distance = std::max(std::size_t{1}, VisibleRows());
    first_ = direction < 0 ? (first_ > distance ? first_ - distance : 0) : first_ + distance;
    Clamp();
}

std::optional<pxRect> LoadBrowser::RowRect(std::size_t index) const {
    if (index < first_ || index >= first_ + VisibleRows() || index >= rows_.size()) return std::nullopt;
    const auto view = Viewport();
    if (view.width < 30.0) return std::nullopt;
    return pxRect(view.x, view.y + static_cast<double>(index - first_) * kRowPitch,
                  std::max(0.0, view.width - 16.0), kRowPitch - 2.0);
}

std::optional<pxRect> LoadBrowser::SaveRect(std::size_t index) const {
    for (std::size_t row = 0; row < rows_.size(); ++row) if (rows_[row].save == index) return RowRect(row);
    return std::nullopt;
}
std::optional<pxRect> LoadBrowser::GroupRect(LoadGroup group) const {
    for (std::size_t row = 0; row < rows_.size(); ++row) if (!rows_[row].save && rows_[row].group == group) return RowRect(row);
    return std::nullopt;
}

pxRect LoadBrowser::Scrollbar() const {
    const auto view = Viewport();
    return {view.x + std::max(0.0, view.width - 10.0), view.y, std::min(8.0, view.width), view.height};
}

pxRect LoadBrowser::Thumb() const {
    const auto track = Scrollbar();
    if (rows_.size() <= VisibleRows() || track.height <= 0.0) return track;
    const double height = std::min(track.height, std::max(14.0, track.height * static_cast<double>(VisibleRows()) / static_cast<double>(rows_.size())));
    const double top = track.y + (track.height - height) * static_cast<double>(first_) / static_cast<double>(rows_.size() - VisibleRows());
    return {track.x, top, track.width, height};
}

void LoadBrowser::Input(const pixie::Input& input) {
    if (Bounds().Contains(input.Cursor())) Scroll(input.Scroll().y);
    if (input.WasPressed(pixie::Key::PageUp)) Page(-1);
    if (input.WasPressed(pixie::Key::PageDown)) Page(1);
    if (input.WasPressed(pixie::Key::Home)) ScrollToStart();
    if (input.WasPressed(pixie::Key::End)) ScrollToEnd();
    if (!input.IsDown(pixie::MouseButton::Left)) dragging_ = false;
    if (dragging_) {
        const auto track = Scrollbar();
        const double travel = track.height - Thumb().height;
        if (travel > 0.0) {
            const double fraction = std::clamp((input.Cursor().y - track.y - grab_) / travel, 0.0, 1.0);
            const auto maximum = rows_.size() > VisibleRows() ? rows_.size() - VisibleRows() : 0;
            first_ = static_cast<std::size_t>(std::lround(fraction * static_cast<double>(maximum)));
        }
    }
}

std::optional<std::size_t> LoadBrowser::Press(pxPoint point) {
    if (Bounds().width < 30.0 || VisibleRows() == 0 || !Bounds().Contains(point)) return std::nullopt;
    if (Scrollbar().Contains(point)) {
        if (Thumb().Contains(point)) { dragging_ = true; grab_ = point.y - Thumb().y; }
        else Page(point.y < Thumb().y ? -1 : 1);
        return std::nullopt;
    }
    for (std::size_t row = first_; row < std::min(rows_.size(), first_ + VisibleRows()); ++row) {
        const auto rect = RowRect(row);
        if (!rect || !rect->Contains(point)) continue;
        if (rows_[row].save) return rows_[row].save;
        auto& expanded = expanded_[static_cast<std::size_t>(rows_[row].group)];
        expanded = !expanded;
        Rebuild();
        return std::nullopt;
    }
    return std::nullopt;
}

void LoadBrowser::Draw(pixie::ScreenCanvas& screen, pxPoint cursor) {
    const auto size = screen.Size();
    SetViewport({static_cast<int>(size.x), static_cast<int>(size.y)});
    const auto bounds = Bounds();
    const auto view = Viewport();
    if (bounds.width < 30 || bounds.height < 20) return;
    screen.Rect({bounds.x, bounds.y}, {bounds.width, bounds.height}, pxColorRgba(16, 20, 32, 250));
    const pixie::TextStyle label{"assets/inter-regular.ttf", 13.0, pxColorRgba(236, 238, 245)};
    const pixie::TextStyle small{"assets/inter-regular.ttf", 11.0, pxColorRgba(170, 181, 198)};
    for (std::size_t index = first_; index < std::min(rows_.size(), first_ + VisibleRows()); ++index) {
        const auto rect = *RowRect(index);
        screen.Rect({rect.x, rect.y}, {rect.width, rect.height}, rect.Contains(cursor) ? pxColorRgba(60, 70, 96) :
                    rows_[index].save ? pxColorRgba(30, 36, 52) : pxColorRgba(44, 52, 72));
        const double room = std::max(0.0, rect.width - 16.0);
        if (!rows_[index].save) {
            const auto group = rows_[index].group;
            const auto count = std::count_if(saves_.begin(), saves_.end(), [group](const SaveInfo& save) { return GroupOf(save) == group; });
            const auto title = std::format("{} {} ({})", expanded_[static_cast<std::size_t>(group)] ? "-" : "+", Title(group), count);
            screen.Text(Fit(screen, title, label, room), {rect.x + 8, rect.y + 5}, label);
            screen.Text(Fit(screen, std::string(Description(group)), small, room), {rect.x + 8, rect.y + 25}, small);
        } else {
            const SaveInfo& save = saves_[*rows_[index].save];
            const std::string action = save.whole ? "Open" : "Insert contents";
            const double actionWidth = screen.MeasureText(action, small).x;
            screen.Text(Fit(screen, save.name, label, room - actionWidth - 12), {rect.x + 8, rect.y + 5}, label);
            if (actionWidth < room) screen.Text(action, {rect.x + rect.width - actionWidth - 8, rect.y + 6}, small);
            const auto detail = std::format("{} top-level {}, {} {} | {} in, {} out", save.pieces,
                save.pieces == 1 ? "piece" : "pieces", save.wires, save.wires == 1 ? "wire" : "wires", save.inputs, save.outputs);
            screen.Text(Fit(screen, detail, small, room), {rect.x + 8, rect.y + 25}, small);
        }
    }
    if (rows_.size() > VisibleRows() && view.height > 0) {
        const auto track = Scrollbar(), thumb = Thumb();
        screen.Rect({track.x, track.y}, {track.width, track.height}, pxColorRgba(30, 36, 52));
        screen.Rect({thumb.x, thumb.y}, {thumb.width, thumb.height}, pxColorRgba(150, 168, 194));
    }
    const double room = std::max(0.0, bounds.width - 16);
    if (!rows_.empty() && VisibleRows() > 0) {
        const auto position = std::format("{} | rows {}-{} of {}", Title(rows_[first_].group), first_ + 1,
            std::min(rows_.size(), first_ + VisibleRows()), rows_.size());
        screen.Text(Fit(screen, position, small, room), {bounds.x + 8, view.y + view.height + 4}, small);
        screen.Text(Fit(screen, "Wheel / PgUp / PgDn | Home / End | Esc: close", small, room),
                    {bounds.x + 8, view.y + view.height + 21}, small);
    } else {
        const auto message = rows_.empty() ? "No saves yet. Ctrl+S saves a circuit or selection." :
            "Enlarge the window to view saved items.";
        screen.Text(Fit(screen, message, small, room), {bounds.x + 8, view.y + view.height + 10}, small);
    }
}
