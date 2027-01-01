#pragma once

#include "Pieces.hpp"
#include "pixie/platform/Input.hpp"
#include "pixie/platform/Window.hpp"
#include <pixie/pxRect.hpp>
#include <string>

namespace pixie { class ScreenCanvas; class World; }

// Player editing limits. The simulator still reads legacy buses up to kMostLanes.
inline constexpr int kEditableBusLanes = 16;
// At 60 simulation steps/sec, a complete high/low pulse needs at least two steps.
inline constexpr double kMaximumClockRate = 30.0;

bool ConfigureBusWidth(pixie::World& world, pixie::Entity piece, int lanes);
bool ConfigureClockRate(pixie::Entity piece, double pulsesPerSecond);

// A small right-click menu for an already placed bus or clock. Draft values apply only on Enter
// or Apply; closing/cancelling leaves the piece and its wiring unchanged.
class PieceMenu {
public:
    bool Open(pixie::Entity piece, pxPoint at, pixie::FramebufferSize viewport);
    bool IsOpen() const { return target_.IsAlive(); }
    void Close() { target_ = {}; }
    void SetViewport(pixie::FramebufferSize viewport);
    std::string Update(pixie::World& world, const pixie::Input& input);
    void Draw(pixie::ScreenCanvas& screen);
    pxRect Bounds() const { return {at_.x, at_.y, 304, 210}; }
    pxRect FieldRect() const { return {at_.x + 48, at_.y + 58, 208, 30}; }
    pxRect MinusRect() const { return {at_.x + 12, at_.y + 58, 30, 30}; }
    pxRect PlusRect() const { return {at_.x + 262, at_.y + 58, 30, 30}; }
    pxRect ApplyRect() const { return {at_.x + 12, at_.y + 168, 132, 30}; }
    pxRect CancelRect() const { return {at_.x + 156, at_.y + 168, 136, 30}; }

private:
    std::string Apply(pixie::World& world);
    bool Clock() const { return target_.Get<Piece>().kind == PieceKind::Clock; }
    pixie::Entity target_;
    pxPoint at_;
    std::string value_;
    std::string error_;
    bool replace_ = true;
};
