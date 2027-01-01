#include "EditHistory.hpp"
#include "Signals.hpp"
#include "pixie/runtime/Name.hpp"
#include "pixie/runtime/Path.hpp"
#include <algorithm>
#include <tuple>

namespace {
auto Fields(const Piece& p) {
    return std::tie(p.kind, p.inputs, p.on, p.label, p.period, p.outputs, p.value, p.width,
                    p.height, p.inputPositions, p.outputPositions, p.portOrder);
}
auto Fields(const Wire& w) { return std::tie(w.from, w.to, w.toPin, w.bends, w.fromPin); }
auto Fields(const Chip& c) {
    return std::tie(c.name, c.contentScale, c.device, c.locked, c.documentPath, c.contentCenter, c.board, c.assembly);
}
auto Fields(const Inside& i) {
    return std::tie(i.chip, i.port, i.position, i.rotation, i.scale, i.face, i.facePosition, i.faceScale);
}
template<class T> bool EqualOptional(const std::optional<T>& a, const std::optional<T>& b) {
    return a.has_value() == b.has_value() && (!a || Fields(*a) == Fields(*b));
}
template<class T> void Set(pixie::Entity e, const std::optional<T>& value) {
    if (value) e.GetWorld().Registry().emplace_or_replace<T>(e.Id(), *value);
    else if (e.Has<T>()) e.Remove<T>();
}
}

entt::entity EditHistory::Key(entt::entity live) const {
    const auto found = originals_.find(live);
    return found == originals_.end() ? live : found->second;
}
entt::entity EditHistory::Live(entt::entity key) const {
    const auto found = replacements_.find(key);
    return found == replacements_.end() ? key : found->second;
}

EditHistory::Snapshot EditHistory::Capture(pixie::World& world) const {
    Snapshot result;
    const auto capture = [&](pixie::Entity e) {
        State s;
        if (const auto* name = e.TryGet<pixie::Name>()) s.name = name->value;
        if (const auto* t = e.TryGet<pixie::Transform2D>()) s.transform = *t;
        if (const auto* p = e.TryGet<Piece>()) s.piece = *p;
        if (const auto* w = e.TryGet<Wire>()) {
            s.wire = *w;
            s.wire->from = Key(w->from); s.wire->to = Key(w->to);
        }
        if (const auto* c = e.TryGet<Chip>()) s.chip = *c;
        if (const auto* i = e.TryGet<Inside>()) {
            s.inside = *i;
            s.inside->chip = Key(i->chip);
            s.transform = {i->position, i->rotation, i->scale};
        }
        result.emplace(Key(e.Id()), std::move(s));
    };
    world.Each<const Piece>([&](pixie::Entity e, const Piece&) { capture(e); });
    world.Each<const Wire>([&](pixie::Entity e, const Wire&) { capture(e); });
    return result;
}

bool EditHistory::Equal(const State& a, const State& b) {
    return a.name == b.name && a.transform.position == b.transform.position &&
        a.transform.rotation == b.transform.rotation && a.transform.scale == b.transform.scale &&
        EqualOptional(a.piece, b.piece) && EqualOptional(a.wire, b.wire) &&
        EqualOptional(a.chip, b.chip) && EqualOptional(a.inside, b.inside);
}

void EditHistory::Begin(pixie::World& world) {
    if (!pending_) pending_ = Capture(world);
}
void EditHistory::Commit(pixie::World& world) {
    if (!pending_) return;
    auto after = Capture(world);
    Edit edit;
    for (const auto& [key, before] : *pending_) {
        const auto found = after.find(key);
        if (found == after.end()) edit.push_back({key, before, std::nullopt});
        else if (!Equal(before, found->second)) edit.push_back({key, before, found->second});
    }
    for (const auto& [key, state] : after)
        if (!pending_->contains(key)) edit.push_back({key, std::nullopt, state});
    pending_.reset();
    if (edit.empty()) return;
    redo_.clear();
    undo_.push_back(std::move(edit));
    // Bound both entry count and changed-entity storage, including large circuit deletion.
    std::size_t changes = 0;
    for (const auto& entry : undo_) changes += entry.size();
    while (undo_.size() > 1 && (undo_.size() > 32 || changes > 200000)) {
        changes -= undo_.front().size(); undo_.erase(undo_.begin());
    }
}

void EditHistory::Apply(pixie::World& world, const Edit& edit, bool forward) {
    // Allocate every restored entity first, then remap all electrical and containment references.
    for (const auto& change : edit) {
        const auto& target = forward ? change.after : change.before;
        if (target && !world.Registry().valid(Live(change.key))) {
            const auto created = world.Create(target->name);
            replacements_[change.key] = created.Id(); originals_[created.Id()] = change.key;
        }
    }
    for (const auto& change : edit) {
        const auto& target = forward ? change.after : change.before;
        auto e = world.Wrap(Live(change.key));
        if (!target) { if (e.IsAlive()) e.Destroy(); continue; }
        auto s = *target;
        if (s.wire) { s.wire->from = Live(s.wire->from); s.wire->to = Live(s.wire->to); }
        if (s.inside) s.inside->chip = Live(s.inside->chip);
        if (s.chip) {
            if (const auto* current = e.TryGet<Chip>()) s.chip->revealed = current->revealed;
            s.chip->placed = false;
        }
        world.Registry().emplace_or_replace<pixie::Transform2D>(e.Id(), s.transform);
        Set(e, s.piece); Set(e, s.chip); Set(e, s.inside); Set(e, s.wire);
        world.Registry().emplace_or_replace<pixie::Name>(e.Id(), s.name);
        if (s.piece) { UpdateLook(e, false); MarkPieceDirty(e); }
        if (s.wire && !e.Has<pixie::Path>()) e.Add<pixie::Path>();
        if (e.Has<BoardWireRoute>()) e.Remove<BoardWireRoute>();
        world.ResetInterpolation(e);
    }
    // Surviving leads can still refer to an entity that was deleted and has just been recreated.
    world.Each<Wire>([&](pixie::Entity, Wire& wire) {
        wire.from = Live(Key(wire.from)); wire.to = Live(Key(wire.to));
    });
    world.Each<Inside>([&](pixie::Entity, Inside& inside) { inside.chip = Live(Key(inside.chip)); });
    MarkWiresChanged(world);
    // Rebuild port caches and presentation, without restoring or rewinding unrelated live signals.
    world.Each<Chip>([](pixie::Entity, Chip& chip) { chip.placed = false; });
    PlaceContents(world, nullptr);
    RouteAllWires(world, false, true);
}
bool EditHistory::Undo(pixie::World& world) {
    Commit(world);
    if (undo_.empty()) return false;
    Apply(world, undo_.back(), false);
    redo_.push_back(std::move(undo_.back())); undo_.pop_back();
    return true;
}
bool EditHistory::Redo(pixie::World& world) {
    if (redo_.empty()) return false;
    Apply(world, redo_.back(), true);
    undo_.push_back(std::move(redo_.back())); redo_.pop_back();
    return true;
}
void EditHistory::Clear() {
    pending_.reset(); undo_.clear(); redo_.clear(); replacements_.clear(); originals_.clear();
}
