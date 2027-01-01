#pragma once

#include "Chips.hpp"
#include "Wires.hpp"
#include <optional>
#include <unordered_map>
#include <vector>

// Authored edits only: live signal queues, elapsed time and camera navigation are not history.
// Capture only at an actual edit, keep only changed entities, and do no work on idle frames.
class EditHistory {
public:
    void Begin(pixie::World& world);
    void Commit(pixie::World& world);
    bool Undo(pixie::World& world);
    bool Redo(pixie::World& world);
    void Clear();
    bool Pending() const { return pending_.has_value(); }
private:
    struct State {
        std::string name;
        pixie::Transform2D transform;
        std::optional<Piece> piece;
        std::optional<Wire> wire;
        std::optional<Chip> chip;
        std::optional<Inside> inside;
    };
    using Snapshot = std::unordered_map<entt::entity, State>;
    struct Change { entt::entity key; std::optional<State> before, after; };
    using Edit = std::vector<Change>;
    Snapshot Capture(pixie::World& world) const;
    static bool Equal(const State& a, const State& b);
    entt::entity Key(entt::entity live) const;
    entt::entity Live(entt::entity key) const;
    void Apply(pixie::World& world, const Edit& edit, bool forward);
    std::optional<Snapshot> pending_;
    std::vector<Edit> undo_, redo_;
    std::unordered_map<entt::entity, entt::entity> replacements_, originals_;
};
