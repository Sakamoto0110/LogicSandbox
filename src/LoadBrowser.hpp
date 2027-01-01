#pragma once

#include "Library.hpp"
#include "pixie/platform/Input.hpp"
#include "pixie/platform/Window.hpp"
#include <pixie/pxRect.hpp>
#include <array>

namespace pixie { class ScreenCanvas; }

// Player-facing uses, not storage folders. A package is a portable representation of any content.
enum class LoadGroup { Circuits, Devices, Chips, Packages, Codex };

class LoadBrowser {
public:
    static constexpr double kRowPitch = 46.0;
    struct Row { LoadGroup group; std::optional<std::size_t> save; };
    static LoadGroup GroupOf(const SaveInfo& save);
    static std::string_view Title(LoadGroup group);
    static std::string_view Description(LoadGroup group);

    void SetSaves(std::vector<SaveInfo> saves);
    const std::vector<SaveInfo>& Saves() const { return saves_; }
    const std::vector<Row>& Rows() const { return rows_; }
    void SetViewport(pixie::FramebufferSize size);
    void Scroll(double notches);
    void ScrollToStart();
    void ScrollToEnd();
    void Input(const pixie::Input& input);
    // Handles headers and scrollbar clicks internally. Returns a save only for a visible entry.
    std::optional<std::size_t> Press(pxPoint point);
    void Draw(pixie::ScreenCanvas& screen, pxPoint cursor);

    pxRect Bounds() const;
    pxRect Viewport() const;
    pxRect Scrollbar() const;
    pxRect Thumb() const;
    std::size_t FirstRow() const { return first_; }
    std::size_t VisibleRows() const;
    bool Expanded(LoadGroup group) const { return expanded_[static_cast<std::size_t>(group)]; }
    std::optional<pxRect> SaveRect(std::size_t index) const;
    std::optional<pxRect> GroupRect(LoadGroup group) const;

private:
    void Rebuild();
    void Clamp();
    void Page(int direction);
    std::optional<pxRect> RowRect(std::size_t index) const;
    std::vector<SaveInfo> saves_;
    std::vector<Row> rows_;
    std::array<bool, 5> expanded_{true, true, false, false, true};
    pixie::FramebufferSize size_{1280, 720};
    std::size_t first_ = 0;
    double remainder_ = 0.0;
    bool dragging_ = false;
    double grab_ = 0.0;
};
