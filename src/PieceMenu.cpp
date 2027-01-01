#include "PieceMenu.hpp"
#include "Chips.hpp"
#include "Signals.hpp"
#include "Wires.hpp"
#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/World.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

namespace {
bool Bus(PieceKind kind) { return kind == PieceKind::Pack || kind == PieceKind::Unpack; }
std::optional<double> Number(const std::string& text) {
    double number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc() || end != text.data() + text.size() || !std::isfinite(number)) return std::nullopt;
    return number;
}
}

bool ConfigureBusWidth(pixie::World& world, pixie::Entity piece, int lanes) {
    if (!piece.IsAlive() || !piece.Has<Piece>() || !Bus(piece.Get<Piece>().kind) || piece.Has<Inside>() ||
        lanes < 1 || lanes > kEditableBusLanes) return false;
    if (piece.Get<Piece>().inputs == lanes) return true;
    piece.Get<Piece>().inputs = lanes;
    RemoveBusWires(world, piece, lanes);
    MarkPieceDirty(piece);
    RouteWiresOf(world, piece);
    return true;
}

bool ConfigureClockRate(pixie::Entity piece, double pulsesPerSecond) {
    if (!piece.IsAlive() || !piece.Has<Piece>() || piece.Get<Piece>().kind != PieceKind::Clock || piece.Has<Inside>() ||
        !std::isfinite(pulsesPerSecond) || pulsesPerSecond < 0.0625 || pulsesPerSecond > kMaximumClockRate) return false;
    // period stores only the high or low half of a pulse. For f complete pulses per simulation
    // second, each half lasts 1/(2*f). This changes timing without replacing the clock's on/off state.
    piece.Get<Piece>().period = 0.5 / pulsesPerSecond;
    if (auto* state = piece.TryGet<PieceState>()) state->elapsed = 0;
    MarkPieceDirty(piece);
    return true;
}

bool PieceMenu::Open(pixie::Entity piece, pxPoint at, pixie::FramebufferSize viewport) {
    if (!piece.IsAlive() || !piece.Has<Piece>() || piece.Has<Inside>()) return false;
    const auto& p = piece.Get<Piece>();
    if (!Bus(p.kind) && p.kind != PieceKind::Clock) return false;
    target_ = piece;
    at_ = at;
    SetViewport(viewport);
    value_ = p.kind == PieceKind::Clock ? std::format("{:g}", 0.5 / std::max(p.period, 1.0 / 64.0)) : std::to_string(p.inputs);
    error_.clear();
    replace_ = true;
    return true;
}

void PieceMenu::SetViewport(pixie::FramebufferSize viewport) {
    at_.x = std::clamp(at_.x, 0.0, std::max(0.0, viewport.width - Bounds().width));
    at_.y = std::clamp(at_.y, 0.0, std::max(0.0, viewport.height - Bounds().height));
}

std::string PieceMenu::Apply(pixie::World& world) {
    const auto number = Number(value_);
    const bool valid = number && (Clock() ? ConfigureClockRate(target_, *number) :
        (*number >= 1 && *number <= kEditableBusLanes && std::floor(*number) == *number &&
         ConfigureBusWidth(world, target_, static_cast<int>(*number))));
    if (!valid) {
        error_ = Clock() ? "Use 0.0625 to 30 pulses/sec." : "Use a whole number from 1 to 16.";
        return {};
    }
    const auto message = Clock() ? std::format("Clock: {:g} complete pulses per simulation second.", *number) :
        std::format("Bus of {} bits.", static_cast<int>(*number));
    Close();
    return message;
}

std::string PieceMenu::Update(pixie::World& world, const pixie::Input& input) {
    if (!IsOpen()) { Close(); return {}; }
    if (input.WasPressed(pixie::Key::Escape) || input.WasPressed(pixie::MouseButton::Right)) { Close(); return {}; }
    if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::Key::KeypadEnter)) return Apply(world);
    if (input.WasPressed(pixie::MouseButton::Left)) {
        const auto cursor = input.Cursor();
        if (!Bounds().Contains(cursor) || CancelRect().Contains(cursor)) { Close(); return {}; }
        if (ApplyRect().Contains(cursor)) return Apply(world);
        if (FieldRect().Contains(cursor)) replace_ = true;
        if (MinusRect().Contains(cursor) || PlusRect().Contains(cursor)) {
            const double value = Number(value_).value_or(1.0) + (PlusRect().Contains(cursor) ? 1 : -1);
            value_ = std::format("{:g}", std::clamp(value, Clock() ? 0.0625 : 1.0, Clock() ? kMaximumClockRate : kEditableBusLanes));
            replace_ = true;
            error_.clear();
        }
    }
    const bool control = input.IsDown(pixie::Key::LeftControl) || input.IsDown(pixie::Key::RightControl);
    if (control && input.WasPressed(pixie::Key::A)) replace_ = true;
    if (control) return {};
    if (input.WasPressed(pixie::Key::Backspace) || input.WasPressed(pixie::Key::Delete)) {
        if (replace_) value_.clear();
        else if (!value_.empty()) value_.pop_back();
        replace_ = false;
    }
    for (int digit = 0; digit <= 9; ++digit) {
        if (input.WasPressed(static_cast<pixie::Key>(static_cast<int>(pixie::Key::Num0) + digit))) {
            if (replace_) value_.clear();
            replace_ = false;
            if (value_.size() < 12) value_ += static_cast<char>('0' + digit);
            error_.clear();
        }
    }
    if (Clock() && input.WasPressed(pixie::Key::Period)) {
        if (replace_) value_.clear();
        replace_ = false;
        if (value_.find('.') == std::string::npos && value_.size() < 12) value_ += '.';
    }
    return {};
}

void PieceMenu::Draw(pixie::ScreenCanvas& screen) {
    if (!IsOpen()) return;
    const auto size = screen.Size();
    SetViewport({static_cast<int>(size.x), static_cast<int>(size.y)});
    const pixie::TextStyle label{"assets/inter-regular.ttf", 14, pxColorRgba(236, 238, 245)};
    const pixie::TextStyle small{"assets/inter-regular.ttf", 12, pxColorRgba(180, 190, 208)};
    const auto box = [&](pxRect rect, pxColorRgba color) { screen.Rect({rect.x, rect.y}, {rect.width, rect.height}, color); };
    box(Bounds(), pxColorRgba(24, 30, 46));
    screen.Text(Clock() ? "Clock settings" : "Bus settings", {at_.x + 12, at_.y + 10}, label);
    screen.Text(Clock() ? "Complete pulses per second" : "Width in bits (1 to 16)", {at_.x + 12, at_.y + 36}, small);
    box(FieldRect(), replace_ ? pxColorRgba(58, 75, 105) : pxColorRgba(40, 48, 66));
    for (const auto rect : {MinusRect(), PlusRect(), ApplyRect(), CancelRect()}) box(rect, pxColorRgba(48, 59, 82));
    screen.Text(value_ + "_", {FieldRect().x + 8, FieldRect().y + 7}, label);
    screen.Text("-", {MinusRect().x + 10, MinusRect().y + 7}, label);
    screen.Text("+", {PlusRect().x + 9, PlusRect().y + 7}, label);
    screen.Text("Apply", {ApplyRect().x + 42, ApplyRect().y + 7}, label);
    screen.Text("Cancel", {CancelRect().x + 42, CancelRect().y + 7}, label);
    screen.Text(Clock() ? "Simulation time; range 0.0625 to 30." : "Changing width disconnects the bus.", {at_.x + 12, at_.y + 101}, small);
    screen.Text(Clock() ? "1 pulse = one high + one low phase." : "Wires on removed bit pins also go.", {at_.x + 12, at_.y + 120}, small);
    screen.Text(error_.empty() ? "Enter: apply | Esc: cancel" : error_, {at_.x + 12, at_.y + 143}, small);
}
