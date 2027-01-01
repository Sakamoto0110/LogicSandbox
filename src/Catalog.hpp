#pragma once

#include "Pieces.hpp"
#include "pixie/platform/Input.hpp"
#include <pixie/pxRect.hpp>
#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pixie { class ScreenCanvas; }

// Built-ins are independent of the player's editable saves. The table is static, so pointers to
// entries remain valid while the user filters the list, changes pages or places several copies.
enum class CatalogPage { Basic, Intermediate, Advanced, Examples };

struct CatalogEntry {
    CatalogPage page;
    std::string_view title;
    std::string_view detail;
    std::string_view group;
    std::string_view circuit;
    std::optional<PieceKind> primitive;
    bool practice = false;
    bool Example() const { return practice || page == CatalogPage::Examples; }
    bool Cpu8() const { return circuit == "8-bit cpu"; }
    bool Bundle() const { return circuit == "modular calculator" || Cpu8(); }
    bool ProcessorLab() const { return circuit == "teaching cpu" || circuit == "pipeline lab"; }
    std::filesystem::path File() const;
};

std::span<const CatalogEntry> CatalogEntries();
// A practice board is generated from the same part a click would place in the sandbox.
const CatalogEntry* PracticeFor(const CatalogEntry& part);
const CatalogEntry* FindExample(std::string_view circuit);
std::filesystem::path CatalogFolder();

class CatalogBrowser {
public:
    void Open(CatalogPage page);
    void Close();
    bool IsOpen() const { return open_; }
    CatalogPage Page() const { return page_; }
    const std::string& Search() const { return search_; }
    bool Confirming() const { return confirm_ != nullptr; }
    void SetViewport(pixie::FramebufferSize size);
    // A result is a placement tool or an explicit import. Closing never changes the circuit.
    const CatalogEntry* Update(const pixie::Input& input, bool hasCircuit);
    void Draw(pixie::ScreenCanvas& screen);
    pxRect Bounds() const;
    pxRect TabRect(CatalogPage page) const;
    std::optional<pxRect> TopicRect(std::size_t topic) const;
    pxRect ConfirmRect(bool accept) const;
    std::optional<pxRect> EntryRect(const CatalogEntry& entry) const;
    std::optional<pxRect> TryRect(const CatalogEntry& entry) const;
    std::size_t Matches() const { return matches_.size(); }
    std::size_t Capacity() const;

private:
    void Filter();
    void SwitchTo(CatalogPage page);
    void Jump(int direction);
    void Select(std::size_t index);
    const CatalogEntry* Activate(const CatalogEntry& entry, bool hasCircuit);
    std::size_t Columns() const;
    double RowHeight() const;
    double TopicHeight() const;
    pxRect Cell(std::size_t slot) const;
    pxRect CloseRect() const;
    pxRect PageRect(int direction) const;
    bool open_ = false;
    CatalogPage page_ = CatalogPage::Basic;
    std::vector<const CatalogEntry*> matches_;
    std::array<std::size_t, 4> counts_{};
    std::size_t selected_ = 0;
    std::size_t topic_ = 0;
    std::size_t first_ = 0;
    double scroll_ = 0.0;
    std::string search_;
    const CatalogEntry* confirm_ = nullptr;
    pixie::FramebufferSize size_{1280, 720};
    pxPoint cursor_{};
};
