#pragma once

#include "Cpu8Assembler.hpp"
#include "pixie/platform/Input.hpp"
#include <pixie/pxRect.hpp>
#include <vector>

namespace pixie { class ScreenCanvas; }
namespace cpu8 {
class ProgramEditor {
public:
    void Open(std::string_view source);
    void Close() { open_ = false; }
    bool IsOpen() const { return open_; }
    const std::string& Source() const { return source_; }
    const Image& Program() const { return image_; }
    // True only for an explicit load of a valid program. Escape discards the draft.
    bool Update(const pixie::Input& input, pxVec2 size);
    void Draw(pixie::ScreenCanvas& screen) const;
    void Error(std::string message) { note_ = std::move(message); }
    static pxRect Button(pxVec2 size, int index);

private:
    bool open_ = false;
    std::string source_, note_;
    Image image_;
    std::size_t cursor_ = 0, anchor_ = 0;
    int first_ = 0, left_ = 0;
    bool dragging_ = false;
    std::vector<std::size_t> starts_;
    struct Edit { std::string source; std::size_t cursor; std::size_t anchor; };
    std::vector<Edit> undo_, redo_;
    pxPoint mouse_;
    void Refresh();
    void Replace(std::string_view text);
    void Restore(bool redo);
    std::size_t Row() const;
    std::size_t End(std::size_t row) const;
    void Reveal(pxVec2 size);
};
} // namespace cpu8
