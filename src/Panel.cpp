#include "Panel.hpp"

#include "Chips.hpp"
#include "Pieces.hpp"
#include "Signals.hpp"
#include "Wires.hpp"

#include "pixie/runtime/ScreenCanvas.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

namespace {

constexpr std::string_view kFont = "assets/inter-regular.ttf";
constexpr double kLeft = 112.0;
constexpr double kTop = 52.0;
constexpr double kRow = 26.0;
constexpr double kBoxWidth = 96.0;
constexpr double kLabelWidth = 16.0;
constexpr double kGap = 8.0;
constexpr double kMargin = 12.0;
constexpr std::size_t kDigits = 19;
constexpr double kBinaryWidth = 286.0;
constexpr std::size_t kBinaryBits = 32;
// GLFW's codes for the keypad's 0 to 9, which the engine's Key does not name.
constexpr int kKeypad0 = 320;

constexpr pxColorRgba kPanel{16, 20, 32, 225};
constexpr pxColorRgba kField{30, 36, 52};
constexpr pxColorRgba kFocused{48, 58, 84};
constexpr pxColorRgba kReadOnly{22, 27, 40};
constexpr pxColorRgba kButton{40, 48, 66};
constexpr pxColorRgba kButtonHot{60, 70, 96};
constexpr pxColorRgba kText{236, 238, 245};
constexpr pxColorRgba kQuiet{150, 158, 176};
constexpr pxColorRgba kWarn{255, 170, 90};
constexpr pxColorRgba kAmber{255, 210, 74};

bool In(const pxRect& r, pxPoint p) {
    return p.x >= r.x && p.x <= r.x + r.width && p.y >= r.y && p.y <= r.y + r.height;
}

// The bit a label names after `prefix` ("A12": 12), when it is the prefix and digits only.
std::optional<std::size_t> BitOf(const std::string& label, char prefix) {
    if (label.size() < 2 || label[0] != prefix) {
        return std::nullopt;
    }
    std::size_t bit = 0;
    const auto [end, error] = std::from_chars(label.data() + 1, label.data() + label.size(), bit);
    if (error != std::errc() || end != label.data() + label.size() || bit > 62) {
        return std::nullopt;
    }
    return bit;
}

void Put(std::vector<pixie::Entity>& bits, std::size_t bit, pixie::Entity entity) {
    if (bits.size() <= bit) {
        bits.resize(bit + 1);
    }
    bits[bit] = entity;
}

std::uint64_t Largest(std::size_t bits) {
    return bits >= 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << bits) - 1;
}

// "0 to 255 (8 bits, A0 to A7)", or why there is no number.
std::string Limits(const std::vector<pixie::Entity>& bits, char name, bool lights = false) {
    if (lights) {
        return std::format("{}: kept by the circuit, read off its lights {}0 to {}{}", name, name, name, bits.size() - 1);
    }
    if (bits.empty()) {
        return std::format("{}: this circuit has no input ports labelled {}0, {}1, ...", name, name, name);
    }
    return std::format("{}: 0 to {} ({} bits, {}0 to {}{})", name, Largest(bits.size()), bits.size(), name, name, bits.size() - 1);
}

void Switch(pixie::Entity port, bool on) {
    if (!port) {
        return;
    }
    port.Get<Piece>().on = on;
    MarkPieceDirty(port);
}

} // namespace

pxRect Panel::BoxRect(int box) {
    const double x = kLeft + kLabelWidth + box * (kLabelWidth + kBoxWidth + kGap);
    return pxRect(x, kTop, kBoxWidth, 24.0);
}

pxRect Panel::BinaryRect(int box) {
    const double x = kLeft + kLabelWidth + box * (kLabelWidth + kBinaryWidth + kGap);
    return pxRect(x, kTop + 30.0, kBinaryWidth, 24.0);
}

pxRect Panel::ComputeRect() {
    const pxRect b = BoxRect(kBoxB);
    return pxRect(b.x + b.width + kGap, kTop, 76.0, 24.0);
}

pxRect Panel::ResetRect() {
    const pxRect c = ComputeRect();
    return pxRect(c.x + c.width + kGap, kTop, 64.0, 24.0);
}

pxRect Panel::ResultRect(pxVec2 view) {
    return pxRect(view.x - kMargin - 150.0, kMargin + 2.0, 150.0, 24.0);
}

pxRect Panel::SliderRect(pxVec2 view) {
    return pxRect(view.x - kMargin - 150.0, kMargin + 2.0 + 2.0 * kRow + 16.0, 150.0, 16.0);
}

pxRect Panel::PauseRect(pxVec2 view) {
    const pxRect slider = SliderRect(view);
    return pxRect(slider.x, slider.y + slider.height + 10.0, 72.0, 24.0);
}

pxRect Panel::StepRect(pxVec2 view) {
    const pxRect pause = PauseRect(view);
    return pxRect(pause.x + pause.width + kGap, pause.y, 70.0, 24.0);
}

pxRect Panel::WiresRect(pxVec2 view) {
    const pxRect pause = PauseRect(view);
    return pxRect(pause.x, pause.y + pause.height + 8.0, 150.0, 20.0);
}

pxRect Panel::SlowRect(pxVec2 view) {
    const pxRect wires = WiresRect(view);
    return pxRect(wires.x, wires.y + wires.height + 6.0, 150.0, 20.0);
}

bool Panel::TakeStep() {
    if (steps_ <= 0) {
        return false;
    }
    --steps_;
    return true;
}

void Panel::SetSignalSpeed(double speed) {
    speed_ = std::clamp(speed, kMinSpeed, kMaxSpeed);
}

Panel::Bits Panel::FindBits(pixie::World& world) {
    Bits bits;
    std::vector<pixie::Entity> lightsA;
    std::vector<pixie::Entity> lightsB;
    for (const auto [id, piece] : world.Registry().view<const Piece>(entt::exclude<Inside>).each()) {
        const pixie::Entity entity = world.Wrap(id);
        if (IsInputPort(piece.kind)) {
            if (piece.label == "Cin") {
                bits.cin = entity;
            } else if (const auto bit = BitOf(piece.label, 'A')) {
                Put(bits.a, *bit, entity);
            } else if (const auto bitB = BitOf(piece.label, 'B')) {
                Put(bits.b, *bitB, entity);
            }
        } else if (IsOutputPort(piece.kind)) {
            if (piece.label == "Cout") {
                bits.cout = entity;
            } else if (piece.label == "NEG") {
                bits.negative = entity;
            } else if (const auto bit = BitOf(piece.label, 'S')) {
                Put(bits.s, *bit, entity);
            } else if (const auto bitA = BitOf(piece.label, 'A')) {
                Put(lightsA, *bitA, entity);
            } else if (const auto bitB = BitOf(piece.label, 'B')) {
                Put(lightsB, *bitB, entity);
            }
        }
    }
    // No switches for a number: its lights, if any, show it.
    if (bits.a.empty() && !lightsA.empty()) {
        bits.a = std::move(lightsA);
        bits.lightsA = true;
    }
    if (bits.b.empty() && !lightsB.empty()) {
        bits.b = std::move(lightsB);
        bits.lightsB = true;
    }
    return bits;
}

std::uint64_t Panel::ValueOf(const std::vector<pixie::Entity>& bits) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < bits.size() && i < 64; ++i) {
        if (bits[i] && OutputOf(bits[i])) {
            value |= std::uint64_t{1} << i;
        }
    }
    return value;
}

Panel::Result Panel::ReadResult(pixie::World& world) {
    const Bits bits = FindBits(world);
    Result result;
    result.any = !bits.s.empty();
    result.bits = static_cast<int>(bits.s.size());
    for (std::size_t i = 0; i < bits.s.size(); ++i) {
        if (bits.s[i] && OutputOf(bits.s[i])) {
            result.value |= std::uint64_t{1} << i;
        }
    }
    result.overflow = bits.cout && OutputOf(bits.cout);
    result.negative = bits.negative && OutputOf(bits.negative);
    result.full = result.value + (result.overflow && bits.s.size() < 64 ? std::uint64_t{1} << bits.s.size() : 0);
    world.Each<const PieceState>([&](pixie::Entity, const PieceState& state) { result.settled = result.settled && !state.dirty; });
    world.Each<const WireState>([&](pixie::Entity, const WireState& state) { result.settled = result.settled && state.front >= 1.0; });
    result.settled = result.settled && ChipsSettled(world);
    return result;
}

std::string Panel::Binary(const std::vector<pixie::Entity>& bits) {
    if (bits.empty()) {
        return "-";
    }
    const std::size_t shown = std::min(bits.size(), kBinaryBits);
    std::string text = bits.size() > shown ? "..." : "0b";
    for (std::size_t i = shown; i-- > 0;) {
        text.push_back(bits[i] && OutputOf(bits[i]) ? '1' : '0');
        if (i > 0 && i % 4 == 0) {
            text.push_back(' ');
        }
    }
    return text;
}

bool Panel::Compute(pixie::World& world, std::string& say) {
    const Bits bits = FindBits(world);
    if ((bits.a.empty() || bits.lightsA) && (bits.b.empty() || bits.lightsB)) {
        if (bits.lightsA || bits.lightsB) {
            // A calculator: its own compute button.
            int pressed = 0;
            world.Each<const Piece>([&](pixie::Entity entity, const Piece& piece) {
                if (piece.kind == PieceKind::Button && piece.label == "compute" && !entity.Has<Inside>()) {
                    HoldButton(entity, true);
                    HoldButton(entity, false);
                    ++pressed;
                }
            });
            if (pressed > 0) {
                say = std::format("Computing {} + {}.", ValueOf(bits.a), ValueOf(bits.b));
                return true;
            }
            say = "Nothing to compute: this circuit keeps A and B itself, and has no button labelled compute.";
            return false;
        }
        say = "Nothing to compute: this circuit has no input ports labelled A0, A1, ... or B0, B1, ...";
        return false;
    }
    std::uint64_t values[2] = {0, 0};
    const std::vector<pixie::Entity>* ports[2] = {&bits.a, &bits.b};
    for (int box = 0; box < 2; ++box) {
        const std::string& text = text_[static_cast<std::size_t>(box)];
        const char name = box == kBoxA ? 'A' : 'B';
        if (text.empty() || bits.Lights(box)) {
            continue;
        }
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), values[box]);
        if (error != std::errc() || end != text.data() + text.size() || values[box] > Largest(ports[box]->size())) {
            say = std::format("Not computed: {} is out of range. {}", name, Limits(*ports[box], name));
            return false;
        }
    }
    for (int box = 0; box < 2; ++box) {
        for (std::size_t i = 0; i < ports[box]->size() && !bits.Lights(box); ++i) {
            Switch((*ports[box])[i], ((values[box] >> i) & 1) != 0);
        }
    }
    Switch(bits.cin, false);
    say = std::format("Computing {} + {}.", values[0], values[1]);
    return true;
}

void Panel::Reset(pixie::World& world, std::string& say) {
    const Bits bits = FindBits(world);
    for (int box = 0; box < 2; ++box) {
        for (const pixie::Entity port : box == kBoxA ? bits.a : bits.b) {
            if (!bits.Lights(box)) {
                Switch(port, false);
            }
        }
    }
    Switch(bits.cin, false);
    text_[0].clear();
    text_[1].clear();
    focus_.reset();
    say = "Every bit is 0.";
}

void Panel::Slide(double x, pxVec2 view) {
    const pxRect track = SliderRect(view);
    const double t = std::clamp((x - track.x) / track.width, 0.0, 1.0);
    // Logarithmic: the middle of the track is the default speed's neighbourhood, each end 16 times off.
    SetSignalSpeed(kMinSpeed * std::pow(kMaxSpeed / kMinSpeed, t));
}

void Panel::Type(const pixie::Input& input, pixie::World& world, std::string& say) {
    std::string& text = text_[static_cast<std::size_t>(*focus_)];
    for (int digit = 0; digit <= 9; ++digit) {
        const bool pressed = input.WasPressed(static_cast<pixie::Key>(static_cast<int>(pixie::Key::Num0) + digit)) ||
                             input.WasPressed(static_cast<pixie::Key>(kKeypad0 + digit));
        if (pressed && text.size() < kDigits) {
            // No leading zeros: "0" then "5" is "5".
            if (text == "0") {
                text.clear();
            }
            text.push_back(static_cast<char>('0' + digit));
        }
    }
    if (input.WasPressed(pixie::Key::Backspace) && !text.empty()) {
        text.pop_back();
    }
    if (input.WasPressed(pixie::Key::Tab)) {
        const int other = *focus_ == kBoxA ? kBoxB : kBoxA;
        if (!FindBits(world).Lights(other)) {
            focus_ = other;
        }
    } else if (input.WasPressed(pixie::Key::Enter) || input.WasPressed(pixie::Key::KeypadEnter)) {
        Compute(world, say);
        focus_.reset();
    } else if (input.WasPressed(pixie::Key::Escape)) {
        focus_.reset();
    }
}

bool Panel::Update(pixie::World& world, const pixie::Input& input, pxVec2 view, std::string& say) {
    cursor_ = input.Cursor();
    view_ = view;
    if (sliding_) {
        Slide(cursor_.x, view);
        if (!input.IsDown(pixie::MouseButton::Left)) {
            sliding_ = false;
        }
        return true;
    }
    if (input.WasPressed(pixie::MouseButton::Left)) {
        if (numberTools_) {
            for (int box = 0; box < 2; ++box) {
                if (In(BoxRect(box), cursor_)) {
                    if (FindBits(world).Lights(box)) {
                        say = std::format("{} is the circuit's own: type it on its pinpad.", box == kBoxA ? 'A' : 'B');
                        focus_.reset();
                    } else {
                        focus_ = box;
                    }
                    return true;
                }
            }
            if (In(ComputeRect(), cursor_)) {
                Compute(world, say);
                focus_.reset();
                return true;
            }
            if (In(ResetRect(), cursor_)) {
                Reset(world, say);
                return true;
            }
        }
        if (In(PauseRect(view), cursor_)) {
            TogglePause();
            say = paused_ ? "Paused: Step (or .) runs one step, Run (or Space) runs again." : "Running.";
            return true;
        }
        if (In(WiresRect(view), cursor_)) {
            showWires_ = !showWires_;
            say = showWires_ ? "Wires shown." : "Wires hidden: they still carry their signals, each in its time.";
            return true;
        }
        if (In(SlowRect(view), cursor_)) {
            SetSlowWires(!SlowWires());
            say = SlowWires() ? std::format("Slow wires: each takes {:.3g} s, and the circuit waits for it.", kWireTime * kSignalSpeed / speed_)
                              : "Fast wires: the circuit runs at its fastest.";
            return true;
        }
        if (In(StepRect(view), cursor_)) {
            if (paused_) {
                RequestStep();
            } else {
                say = "Step runs one step of a paused circuit: Pause (or Space) first.";
            }
            return true;
        }
        const pxRect slider = SliderRect(view);
        if (In(pxRect(slider.x - 6.0, slider.y - 6.0, slider.width + 12.0, slider.height + 12.0), cursor_)) {
            sliding_ = true;
            Slide(cursor_.x, view);
            return true;
        }
        if (numberTools_ && (In(ResultRect(view), cursor_) || In(BinaryRect(kBoxA), cursor_) || In(BinaryRect(kBoxB), cursor_))) {
            return true;
        }
        // A click anywhere else leaves the box, and is the sandbox's.
        focus_.reset();
        return false;
    }
    if (numberTools_ && focus_) {
        Type(input, world, say);
        return true;
    }
    return false;
}

void Panel::Draw(pixie::World& world, pixie::ScreenCanvas& screen) {
    const pixie::TextStyle label{kFont, 13.0, kText};
    const pixie::TextStyle small{kFont, 11.0, kQuiet};
    const pxVec2 view = screen.Size();
    const auto button = [&](const pxRect& r, std::string_view text) {
        screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), In(r, cursor_) ? kButtonHot : kButton);
        const pxVec2 size = screen.MeasureText(text, label);
        screen.Text(text, pxPoint(r.x + (r.width - size.x) * 0.5, r.y + (r.height - size.y) * 0.5), label);
    };

    // A and B, Compute, Reset; under them, A and B in binary.
    if (numberTools_) {
        const Bits bits = FindBits(world);
        const pxRect last = ResetRect();
        const pxRect lastBinary = BinaryRect(kBoxB);
        const double right = std::max(last.x + last.width, lastBinary.x + lastBinary.width);
        screen.Rect(pxPoint(kLeft - 6.0, kTop - 6.0), pxVec2(right - kLeft + 12.0, 66.0), kPanel);
        for (int box = 0; box < 2; ++box) {
            const pxRect r = BinaryRect(box);
            screen.Text(box == kBoxA ? "A" : "B", pxPoint(r.x - kLabelWidth + 2.0, r.y + 4.0), small);
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), kReadOnly);
            const std::vector<pixie::Entity>& ports = box == kBoxA ? bits.a : bits.b;
            screen.Text(Binary(ports), pxPoint(r.x + 6.0, r.y + 5.0), ports.empty() ? small : pixie::TextStyle{kFont, 12.0, kAmber});
        }
        for (int box = 0; box < 2; ++box) {
            const pxRect r = BoxRect(box);
            screen.Text(box == kBoxA ? "A" : "B", pxPoint(r.x - kLabelWidth + 2.0, r.y + 4.0), label);
            screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), focus_ == box ? kFocused : kField);
            if (bits.Lights(box)) {
                // Read off the lights, not typed.
                screen.Rect(pxPoint(r.x, r.y), pxVec2(r.width, r.height), kReadOnly);
                screen.Text(std::format("{}", ValueOf(box == kBoxA ? bits.a : bits.b)), pxPoint(r.x + 6.0, r.y + 4.0),
                            pixie::TextStyle{kFont, 13.0, kAmber});
                continue;
            }
            const std::string& text = text_[static_cast<std::size_t>(box)];
            const bool caret = focus_ == box;
            screen.Text(text.empty() && !caret ? std::string("0") : text + (caret ? "_" : ""), pxPoint(r.x + 6.0, r.y + 4.0),
                        text.empty() && !caret ? small : label);
        }
        button(ComputeRect(), "Compute");
        button(ResetRect(), "Reset");

        // The result, read off the lights, and an overflow under it.
        const Result result = ReadResult(world);
        const pxRect out = ResultRect(view);
        const pixie::TextStyle resultStyle{kFont, 14.0, result.overflow ? kWarn : kAmber};
        const pxVec2 tag = screen.MeasureText("result:", label);
        screen.Rect(pxPoint(out.x - tag.x - 16.0, out.y - 6.0), pxVec2(out.width + tag.x + 22.0, 36.0), kPanel);
        screen.Text("result:", pxPoint(out.x - tag.x - 8.0, out.y + 4.0), label);
        screen.Rect(pxPoint(out.x, out.y), pxVec2(out.width, out.height), kField);
        const std::string value = result.any ? std::format("{}{}", result.negative ? "-" : "", result.value) : std::string("-");
        screen.Text(value, pxPoint(out.x + 6.0, out.y + 3.0), resultStyle);
        if (result.any && !result.settled) {
            const pxVec2 size = screen.MeasureText("settling", small);
            screen.Text("settling", pxPoint(out.x + out.width - size.x - 6.0, out.y + 6.0), small);
        }
        double below = out.y + out.height + 10.0;
        if (result.overflow) {
            const std::string warn = std::format("Arithmetic overflow: the sum needs {} bits (Cout is lit); in full it is {}.",
                                                 result.bits + 1, result.full);
            const pixie::TextStyle style{kFont, 12.0, kWarn};
            const pxVec2 size = screen.MeasureText(warn, style);
            screen.Rect(pxPoint(view.x - kMargin - size.x - 12.0, below - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
            screen.Text(warn, pxPoint(view.x - kMargin - size.x - 6.0, below), style);
        }

    }
    // Simulation controls remain independent of the circuit's operating interface.
    const pxRect track = SliderRect(view);
    const std::string speed = std::format("wire time: {:.3g} s (x{:.2g})", kWireTime * kSignalSpeed / speed_, speed_ / kSignalSpeed);
    const pxVec2 speedSize = screen.MeasureText(speed, small);
    const pxRect pause = PauseRect(view);
    screen.Rect(pxPoint(track.x - 8.0, track.y - speedSize.y - 10.0),
                pxVec2(track.width + 16.0, SlowRect(view).y + SlowRect(view).height + 6.0 - (track.y - speedSize.y - 10.0)), kPanel);
    button(pause, paused_ ? "Run" : "Pause");
    button(StepRect(view), "Step");
    // The wires' checkbox.
    const pxRect wires = WiresRect(view);
    screen.Rect(pxPoint(wires.x, wires.y), pxVec2(wires.height, wires.height), In(wires, cursor_) ? kButtonHot : kButton);
    if (showWires_) {
        screen.Rect(pxPoint(wires.x + 5.0, wires.y + 5.0), pxVec2(wires.height - 10.0, wires.height - 10.0), kAmber);
    }
    screen.Text("show wires", pxPoint(wires.x + wires.height + 8.0, wires.y + 3.0), small);
    // The slow wires' checkbox: the slider at its slow end.
    const pxRect slow = SlowRect(view);
    screen.Rect(pxPoint(slow.x, slow.y), pxVec2(slow.height, slow.height), In(slow, cursor_) ? kButtonHot : kButton);
    if (SlowWires()) {
        screen.Rect(pxPoint(slow.x + 5.0, slow.y + 5.0), pxVec2(slow.height - 10.0, slow.height - 10.0), kAmber);
    }
    screen.Text("slow wires", pxPoint(slow.x + slow.height + 8.0, slow.y + 3.0), small);
    screen.Text(speed, pxPoint(track.x, track.y - speedSize.y - 4.0), small);
    screen.Rect(pxPoint(track.x, track.y + track.height * 0.5 - 2.0), pxVec2(track.width, 4.0), kField);
    const double t = std::log(speed_ / kMinSpeed) / std::log(kMaxSpeed / kMinSpeed);
    screen.Rect(pxPoint(track.x + t * track.width - 4.0, track.y), pxVec2(8.0, track.height), sliding_ ? kAmber : kText);

    // The limits, over a hovered box.
    if (!numberTools_) return;
    const Bits bits = FindBits(world);
    for (int box = 0; box < 2; ++box) {
        const pxRect r = BoxRect(box);
        if (!In(r, cursor_)) {
            continue;
        }
        const std::string limits = Limits(box == kBoxA ? bits.a : bits.b, box == kBoxA ? 'A' : 'B', bits.Lights(box));
        const pxVec2 size = screen.MeasureText(limits, label);
        const pxPoint at(r.x, r.y + r.height + 10.0);
        screen.Rect(pxPoint(at.x - 6.0, at.y - 4.0), pxVec2(size.x + 12.0, size.y + 8.0), kPanel);
        screen.Text(limits, at, label);
    }
}
