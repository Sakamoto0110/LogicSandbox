#include "Wires.hpp"

#include "Chips.hpp"
#include "Signals.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <set>

namespace {

constexpr double kEpsilon = 1e-6;

bool IsHorizontal(pxVec2 direction) {
    return std::abs(direction.x) >= std::abs(direction.y);
}

// Adds the run from `from` to `to` to `points`: along X first when `horizontalFirst`, else along Y,
// with the corner between. Returns whether the last run is horizontal.
bool AddRun(std::vector<pxPoint>& points, pxPoint from, pxPoint to, bool horizontalFirst) {
    const bool moveX = std::abs(to.x - from.x) > kEpsilon;
    const bool moveY = std::abs(to.y - from.y) > kEpsilon;
    if (moveX && moveY) {
        points.push_back(horizontalFirst ? pxPoint(to.x, from.y) : pxPoint(from.x, to.y));
        points.push_back(to);
        return !horizontalFirst;
    }
    points.push_back(to);
    return moveX || !moveY;
}

// Drops repeated points, and points a line passes straight through.
std::vector<pxPoint> Simplify(const std::vector<pxPoint>& points) {
    std::vector<pxPoint> out;
    for (const pxPoint p : points) {
        if (!out.empty() && std::abs(out.back().x - p.x) < kEpsilon && std::abs(out.back().y - p.y) < kEpsilon) {
            continue;
        }
        if (out.size() >= 2) {
            const pxVec2 a = out.back() - out[out.size() - 2];
            const pxVec2 b = p - out.back();
            const double cross = a.x * b.y - a.y * b.x;
            const double dot = a.x * b.x + a.y * b.y;
            if (std::abs(cross) < kEpsilon && dot > 0.0) {
                out.back() = p;
                continue;
            }
        }
        out.push_back(p);
    }
    return out;
}

// The route's start: out of the pin, then through the bends, each a corner. Returns whether the
// last run is horizontal.
bool RouteStart(std::vector<pxPoint>& points, const Pin& from, std::span<const pxPoint> bends) {
    points.push_back(from.end);
    const pxPoint lead = from.end + from.out * kLead;
    points.push_back(lead);
    bool horizontal = IsHorizontal(from.out);
    pxPoint at = lead;
    for (const pxPoint bend : bends) {
        horizontal = AddRun(points, at, bend, !horizontal);
        at = bend;
    }
    return horizontal;
}

double Orientation(pxPoint a, pxPoint b, pxPoint c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool Between(double a, double b, double v) {
    return v >= std::min(a, b) - kEpsilon && v <= std::max(a, b) + kEpsilon;
}

bool OnSegment(pxPoint a, pxPoint b, pxPoint p) {
    return std::abs(Orientation(a, b, p)) < kEpsilon && Between(a.x, b.x, p.x) && Between(a.y, b.y, p.y);
}

bool SegmentsTouch(pxPoint a, pxPoint b, pxPoint c, pxPoint d) {
    const double o1 = Orientation(a, b, c);
    const double o2 = Orientation(a, b, d);
    const double o3 = Orientation(c, d, a);
    const double o4 = Orientation(c, d, b);
    const auto sign = [](double v) { return v > kEpsilon ? 1 : (v < -kEpsilon ? -1 : 0); };
    if (sign(o1) * sign(o2) < 0 && sign(o3) * sign(o4) < 0) {
        return true;
    }
    return OnSegment(a, b, c) || OnSegment(a, b, d) || OnSegment(c, d, a) || OnSegment(c, d, b);
}

// Where a piece's pins are for routing its wires: in the World, or in its chip's content space when it
// lies in one, where its wires' routes are kept.
std::optional<PieceGeometry> RouteGeometryOf(pixie::Entity piece) {
    if (piece.IsAlive() && piece.Has<Piece>()) {
        if (piece.Has<Inside>()) {
            return GeometryOf(piece.Get<Piece>(), ChipLocalTransform(piece));
        }
    }
    return GeometryOf(piece);
}

// The pin of `piece`, for routing: its output `index`, or its input `index`.
std::optional<Pin> OutputPin(pixie::Entity piece, int index) {
    const auto geometry = RouteGeometryOf(piece);
    return geometry && index >= 0 ? geometry->Output(static_cast<std::size_t>(index)) : std::nullopt;
}

std::optional<Pin> InputOf(pixie::Entity piece, int index) {
    const auto geometry = RouteGeometryOf(piece);
    if (!geometry || index < 0 || static_cast<std::size_t>(index) >= geometry->inputs.size()) {
        return std::nullopt;
    }
    return geometry->inputs[static_cast<std::size_t>(index)];
}

void MarkDirty(pixie::World& world, entt::entity piece) {
    if (world.Registry().valid(piece)) {
        MarkPieceDirty(world.Wrap(piece));
    }
}

} // namespace

std::string_view Explain(WireProblem problem) {
    switch (problem) {
    case WireProblem::None:
        return "";
    case WireProblem::FromInput:
        return "A wire starts at an output: the dot, not a ring.";
    case WireProblem::ToItself:
        return "A gate cannot feed its own input.";
    case WireProblem::NoSuchInput:
        return "That piece has no such input.";
    case WireProblem::InputTaken:
        return "That input is already wired; an input takes one wire.";
    case WireProblem::Width:
        return "A bus goes from a pack to an unpack of the same width; a wire, from a pin of one bit to another.";
    }
    return "";
}

std::vector<pxPoint> RouteWire(const Pin& from, std::span<const pxPoint> bends, const Pin& to) {
    std::vector<pxPoint> points;
    RouteStart(points, from, bends);
    // Into the input along its pin: the last run before the lead-in crosses the pin's direction.
    const pxPoint lead = to.end + to.out * kLead;
    AddRun(points, points.back(), lead, IsHorizontal(to.out));
    points.push_back(to.end);
    return Simplify(points);
}

std::vector<pxPoint> RouteToPoint(const Pin& from, std::span<const pxPoint> bends, pxPoint end) {
    std::vector<pxPoint> points;
    const bool horizontal = RouteStart(points, from, bends);
    AddRun(points, points.back(), end, !horizontal);
    return Simplify(points);
}

bool PolylinesTouch(std::span<const pxPoint> a, std::span<const pxPoint> b) {
    for (std::size_t i = 0; i + 1 < a.size(); ++i) {
        for (std::size_t j = 0; j + 1 < b.size(); ++j) {
            if (SegmentsTouch(a[i], a[i + 1], b[j], b[j + 1])) {
                return true;
            }
        }
    }
    return false;
}

namespace {

// The directions a polyline leaves `at` in, one per run that meets it: toward the far end of each.
std::vector<pxVec2> DirectionsAt(std::span<const pxPoint> line, pxPoint at) {
    std::vector<pxVec2> directions;
    const auto add = [&](pxVec2 d) {
        const double length = std::hypot(d.x, d.y);
        if (length <= kJunctionMerge) {
            return;
        }
        const pxVec2 unit = d / length;
        for (const pxVec2 e : directions) {
            if (std::abs(e.x - unit.x) < 1e-6 && std::abs(e.y - unit.y) < 1e-6) {
                return;
            }
        }
        directions.push_back(unit);
    };
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const pxPoint a = line[i];
        const pxPoint b = line[i + 1];
        const pxVec2 r = b - a;
        const double rr = r.x * r.x + r.y * r.y;
        if (rr <= 0.0) {
            continue;
        }
        const double t = std::clamp(((at.x - a.x) * r.x + (at.y - a.y) * r.y) / rr, 0.0, 1.0);
        const pxPoint nearest = a + r * t;
        if (std::hypot(nearest.x - at.x, nearest.y - at.y) > kJunctionMerge) {
            continue;
        }
        add(a - at);
        add(b - at);
    }
    return directions;
}

// Whether two polylines run together on every side of `at`: it lies inside a stretch they share, as
// where they turn a corner together, and is not where they meet.
bool Together(std::span<const pxPoint> a, std::span<const pxPoint> b, pxPoint at) {
    const std::vector<pxVec2> da = DirectionsAt(a, at);
    const std::vector<pxVec2> db = DirectionsAt(b, at);
    if (da.size() != db.size()) {
        return false;
    }
    return std::all_of(da.begin(), da.end(), [&](pxVec2 d) {
        return std::any_of(db.begin(), db.end(), [&](pxVec2 e) { return std::abs(e.x - d.x) < 1e-6 && std::abs(e.y - d.y) < 1e-6; });
    });
}

} // namespace

std::vector<pxPoint> PolylineContacts(std::span<const pxPoint> a, std::span<const pxPoint> b) {
    constexpr double kEps = 1e-9;
    std::vector<pxPoint> points;
    const auto add = [&](pxPoint p) {
        for (const pxPoint q : points) {
            if (std::abs(q.x - p.x) <= kJunctionMerge && std::abs(q.y - p.y) <= kJunctionMerge) {
                return;
            }
        }
        points.push_back(p);
    };
    for (std::size_t i = 0; i + 1 < a.size(); ++i) {
        const pxPoint p = a[i];
        const pxVec2 r = a[i + 1] - a[i];
        const double rr = r.x * r.x + r.y * r.y;
        for (std::size_t j = 0; j + 1 < b.size(); ++j) {
            const pxPoint q = b[j];
            const pxVec2 s = b[j + 1] - b[j];
            const double denominator = r.x * s.y - r.y * s.x;
            const pxVec2 qp = q - p;
            const double scale = std::max({std::abs(r.x), std::abs(r.y), std::abs(s.x), std::abs(s.y), 1.0});
            if (std::abs(denominator) > kEps * scale * scale) {
                // Not parallel: they meet where both parameters lie on their segments.
                const double t = (qp.x * s.y - qp.y * s.x) / denominator;
                const double u = (qp.x * r.y - qp.y * r.x) / denominator;
                if (t >= -kEps && t <= 1.0 + kEps && u >= -kEps && u <= 1.0 + kEps) {
                    add(p + r * std::clamp(t, 0.0, 1.0));
                }
                continue;
            }
            // Parallel: on one line, they share the stretch between the inner two of their ends.
            if (std::abs(qp.x * r.y - qp.y * r.x) > kEps * scale * scale || rr <= 0.0) {
                continue;
            }
            const double t0 = (qp.x * r.x + qp.y * r.y) / rr;
            const double t1 = t0 + (s.x * r.x + s.y * r.y) / rr;
            const double from = std::max(0.0, std::min(t0, t1));
            const double to = std::min(1.0, std::max(t0, t1));
            if (from <= to + kEps) {
                add(p + r * from);
                add(p + r * std::min(std::max(to, from), 1.0));
            }
        }
    }
    // Inside a stretch they share, as at a corner they turn together, they do not meet.
    std::erase_if(points, [&](pxPoint at) { return Together(a, b, at); });
    return points;
}

std::vector<pxPoint> WireLine(pixie::Entity wire) {
    std::vector<pxPoint> line;
    const auto* path = wire.TryGet<pixie::Path>();
    if (path == nullptr) {
        return line;
    }
    const pixie::Transform2D transform = wire.Has<pixie::Transform2D>() ? wire.Get<pixie::Transform2D>() : pixie::Transform2D{};
    const double c = std::cos(transform.rotation);
    const double s = std::sin(transform.rotation);
    line.reserve(path->points.size());
    for (const pxPoint& p : path->points) {
        const double x = p.x * transform.scale.x;
        const double y = p.y * transform.scale.y;
        line.emplace_back(transform.position.x + c * x - s * y, transform.position.y + s * x + c * y);
    }
    return line;
}

std::vector<Junction> FindJunctions(std::span<const pixie::Entity> wires) {
    struct Laid {
        pixie::Entity wire;
        entt::entity from;
        int fromPin;
        std::vector<pxPoint> line;
        double left, top, right, bottom;
    };
    std::vector<Laid> laid;
    laid.reserve(wires.size());
    for (const pixie::Entity wire : wires) {
        const auto* w = wire.IsAlive() ? wire.TryGet<Wire>() : nullptr;
        std::vector<pxPoint> line = w != nullptr ? WireLine(wire) : std::vector<pxPoint>{};
        if (line.size() < 2) {
            continue;
        }
        Laid entry{wire, w->from, w->fromPin, std::move(line), 0.0, 0.0, 0.0, 0.0};
        entry.left = entry.right = entry.line.front().x;
        entry.top = entry.bottom = entry.line.front().y;
        for (const pxPoint p : entry.line) {
            entry.left = std::min(entry.left, p.x);
            entry.right = std::max(entry.right, p.x);
            entry.top = std::min(entry.top, p.y);
            entry.bottom = std::max(entry.bottom, p.y);
        }
        laid.push_back(std::move(entry));
    }
    std::vector<Junction> junctions;
    const auto join = [&](pxPoint at, pixie::Entity a, pixie::Entity b) {
        for (Junction& j : junctions) {
            if (std::abs(j.at.x - at.x) <= kJunctionMerge && std::abs(j.at.y - at.y) <= kJunctionMerge) {
                for (const pixie::Entity wire : {a, b}) {
                    if (std::none_of(j.wires.begin(), j.wires.end(), [&](pixie::Entity e) { return e.Id() == wire.Id(); })) {
                        j.wires.push_back(wire);
                    }
                }
                return;
            }
        }
        junctions.push_back(Junction{at, {a, b}});
    };
    for (std::size_t i = 0; i < laid.size(); ++i) {
        for (std::size_t j = i + 1; j < laid.size(); ++j) {
            const Laid& a = laid[i];
            const Laid& b = laid[j];
            // The same output's wires carry its signal, and meet at its pin: no junction.
            if (a.from == b.from && a.fromPin == b.fromPin) {
                continue;
            }
            if (a.right + kJunctionMerge < b.left || b.right + kJunctionMerge < a.left || a.bottom + kJunctionMerge < b.top ||
                b.bottom + kJunctionMerge < a.top) {
                continue;
            }
            for (const pxPoint at : PolylineContacts(a.line, b.line)) {
                join(at, a.wire, b.wire);
            }
        }
    }
    // Each junction's wires in the order they were given.
    for (Junction& j : junctions) {
        std::sort(j.wires.begin(), j.wires.end(), [&](pixie::Entity x, pixie::Entity y) {
            const auto rank = [&](pixie::Entity e) {
                return std::find_if(laid.begin(), laid.end(), [&](const Laid& l) { return l.wire.Id() == e.Id(); }) - laid.begin();
            };
            return rank(x) < rank(y);
        });
    }
    return junctions;
}

std::optional<PieceGeometry> GeometryOf(pixie::Entity piece) {
    if (!piece.IsAlive() || !piece.Has<Piece>() || !piece.Has<pixie::Transform2D>()) {
        return std::nullopt;
    }
    return GeometryOf(piece.Get<Piece>(), piece.Get<pixie::Transform2D>());
}

WireProblem CheckWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin,
                      std::span<const pxPoint> /*route*/, pixie::Entity ignore, int fromPin) {
    if (from.Id() == to.Id()) {
        return WireProblem::ToItself;
    }
    if (!InputOf(to, toPin)) {
        return WireProblem::NoSuchInput;
    }
    if (OutputLanes(from.Get<Piece>(), fromPin).count != InputLanes(to.Get<Piece>(), toPin).count) {
        return WireProblem::Width;
    }
    WireProblem problem = WireProblem::None;
    world.Each<const Wire>([&](pixie::Entity other, const Wire& wire) {
        if (problem != WireProblem::None || (ignore.IsAlive() && other.Id() == ignore.Id()) || other.Has<Inside>()) {
            return;
        }
        if (wire.to == to.Id() && wire.toPin == toPin) {
            problem = WireProblem::InputTaken;
        }
    });
    return problem;
}

pixie::Entity CreateWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin, std::vector<pxPoint> bends,
                         int fromPin) {
    pixie::Entity entity = world.Create("wire");
    entity.Add<pixie::Transform2D>();
    pixie::Path& path = entity.Add<pixie::Path>();
    const Lanes lanes = OutputLanes(from.Get<Piece>(), fromPin);
    // A bus is drawn thick.
    path.width = lanes.count > 1 ? 7.0 : 3.0;
    path.cornerRadius = 8.0;
    path.color = kLow;
    path.fillColor = kLow;
    path.fill = 0.0;
    entity.Add<Wire>(Wire{from.Id(), to.Id(), toPin, std::move(bends), fromPin});
    WireState& state = entity.Add<WireState>();
    if (const auto* source = from.TryGet<PieceState>(); source != nullptr && fromPin >= 0) {
        state.sent = LanesValue(source->outputs, lanes);
    }
    state.front = 0.0;
    state.pending.push_back({state.sent, 0.0});
    pixie::AddToScene(entity);
    RouteAgain(world, entity);
    return entity;
}

bool RouteAgain(pixie::World& world, pixie::Entity entity) {
    auto* wire = entity.TryGet<Wire>();
    auto* path = entity.TryGet<pixie::Path>();
    if (wire == nullptr || path == nullptr) {
        return false;
    }
    if (!world.Registry().valid(wire->from) || !world.Registry().valid(wire->to)) {
        return false;
    }
    const auto from = OutputPin(world.Wrap(wire->from), wire->fromPin);
    const auto to = InputOf(world.Wrap(wire->to), wire->toPin);
    if (!from || !to) {
        return false;
    }
    auto* detour = entity.TryGet<BoardWireRoute>();
    if (detour && detour->authoredBends != wire->bends) {
        world.Registry().remove<BoardWireRoute>(entity.Id());
        detour = nullptr;
    }
    path->points = RouteWire(*from, detour ? detour->bends : wire->bends, *to);
    // A bus is drawn thick, loaded or made.
    path->width = WireLanes(world, *wire) > 1 ? 7.0 : 3.0;
    return true;
}

std::optional<std::size_t> EnsureWireBend(pixie::World& world, pixie::Entity entity, pxPoint at) {
    auto* wire = entity.TryGet<Wire>();
    if (!wire || !world.Registry().valid(wire->from) || !world.Registry().valid(wire->to)) return std::nullopt;
    for (std::size_t i = 0; i < wire->bends.size(); ++i)
        if (std::hypot(wire->bends[i].x - at.x, wire->bends[i].y - at.y) <= kJunctionMerge) return i;
    const auto from = OutputPin(world.Wrap(wire->from), wire->fromPin);
    const auto to = InputOf(world.Wrap(wire->to), wire->toPin);
    if (!from || !to) return std::nullopt;
    // Use the unsimplified route so a collinear authored bend still keeps its ordering.
    std::vector<pxPoint> points{from->end, from->end + from->out * kLead};
    bool horizontal = IsHorizontal(from->out);
    const auto insert = [&](std::size_t index, std::size_t first) -> std::optional<std::size_t> {
        for (std::size_t i = first; i + 1 < points.size(); ++i) {
            if (OnSegment(points[i], points[i + 1], at)) {
                wire->bends.insert(wire->bends.begin() + static_cast<std::ptrdiff_t>(index), at);
                return index;
            }
        }
        return std::nullopt;
    };
    if (const auto found = insert(0, 0)) return found;
    for (std::size_t i = 0; i < wire->bends.size(); ++i) {
        const auto first = points.size() - 1;
        horizontal = AddRun(points, points.back(), wire->bends[i], !horizontal);
        if (const auto found = insert(i, first)) return found;
    }
    const auto first = points.size() - 1;
    AddRun(points, points.back(), to->end + to->out * kLead, IsHorizontal(to->out));
    points.push_back(to->end);
    return insert(wire->bends.size(), first);
}

std::vector<pixie::Entity> WiresOf(pixie::World& world, pixie::Entity piece) {
    std::vector<pixie::Entity> found;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (wire.from == piece.Id() || wire.to == piece.Id()) {
            found.push_back(entity);
        }
    });
    return found;
}

pixie::Entity WireInto(pixie::World& world, pixie::Entity piece, int pin) {
    pixie::Entity found;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (wire.to == piece.Id() && wire.toPin == pin) {
            found = entity;
        }
    });
    return found;
}

void RouteWiresOf(pixie::World& world, pixie::Entity piece) {
    for (const pixie::Entity wire : WiresOf(world, piece)) {
        RouteAgain(world, wire);
    }
}

std::vector<pixie::Entity> BusHighlightWires(pixie::World& world, pixie::Entity wire) {
    if (!wire.Has<Wire>() || WireLanes(world, wire.Get<Wire>()) <= 1) return {wire};
    std::set<entt::entity> adapters;
    std::vector<pixie::Entity> buses{wire};
    const auto addAdapter = [&](entt::entity id) {
        const auto* p = world.Registry().try_get<Piece>(id);
        if (p && (p->kind == PieceKind::Pack || p->kind == PieceKind::Unpack)) adapters.insert(id);
    };
    addAdapter(wire.Get<Wire>().from); addAdapter(wire.Get<Wire>().to);
    // Fanout shares the same pack; include every unpack of that output.
    world.Each<const Wire>([&](pixie::Entity e, const Wire& w) {
        if (w.from == wire.Get<Wire>().from && w.fromPin == wire.Get<Wire>().fromPin && e != wire) {
            buses.push_back(e); addAdapter(w.to);
        }
    });
    world.Each<const Wire>([&](pixie::Entity e, const Wire& w) {
        if ((adapters.contains(w.from) || adapters.contains(w.to)) && WireLanes(world, w) == 1) buses.push_back(e);
    });
    return buses;
}

namespace {

// What a wire's route depends on: its ends' places and shapes, its pins, and its bends (not saved).
struct RoutedFrom {
    std::uint64_t key = 0;
};

std::uint64_t Mix(std::uint64_t key, double value) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return (key ^ bits) * 1099511628211ull + 0x9e3779b97f4a7c15ull;
}

std::uint64_t RouteKey(pixie::World& world, const Wire& wire) {
    std::uint64_t key = 1469598103934665603ull;
    for (const entt::entity end : {wire.from, wire.to}) {
        if (!world.Registry().valid(end)) {
            return 0;
        }
        const pixie::Entity piece = world.Wrap(end);
        const auto* transform = piece.TryGet<pixie::Transform2D>();
        const auto* p = piece.TryGet<Piece>();
        if (transform == nullptr || p == nullptr) {
            return 0;
        }
        for (const double value : {transform->position.x, transform->position.y, transform->rotation, transform->scale.x,
                                   transform->scale.y, static_cast<double>(p->kind), static_cast<double>(p->inputs),
                                   static_cast<double>(p->outputs), p->width, p->height}) {
            key = Mix(key, value);
        }
        for (const auto* positions : {&p->inputPositions, &p->outputPositions}) {
            key = Mix(key, static_cast<double>(positions->size()));
            for (const auto position : *positions) key = Mix(Mix(key, position.x), position.y);
        }
    }
    key = Mix(key, wire.fromPin);
    key = Mix(key, wire.toPin);
    for (const pxPoint bend : wire.bends) {
        key = Mix(Mix(key, bend.x), bend.y);
    }
    return key;
}

} // namespace

void RouteAllWires(pixie::World& world, bool removeBroken, bool inside) {
    std::vector<pixie::Entity> broken;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (!inside && entity.Has<Inside>()) {
            return;
        }
        // Routed already as it is: its ends and bends have not moved since.
        const std::uint64_t key = RouteKey(world, wire);
        if (const auto* routed = entity.TryGet<RoutedFrom>(); routed != nullptr && key != 0 && routed->key == key) {
            return;
        }
        if (!RouteAgain(world, entity) && removeBroken) {
            broken.push_back(entity);
            return;
        }
        world.Registry().emplace_or_replace<RoutedFrom>(entity.Id(), RoutedFrom{key});
    });
    for (pixie::Entity wire : broken) {
        wire.Destroy();
    }
}

void RemoveWire(pixie::World& world, pixie::Entity wire) {
    if (const auto* w = wire.TryGet<Wire>()) {
        MarkDirty(world, w->to);
    }
    wire.Destroy();
}

bool RemoveBend(pixie::World& world, pixie::Entity wire, std::size_t index) {
    auto* w = wire.TryGet<Wire>();
    if (w == nullptr || index >= w->bends.size()) {
        return false;
    }
    w->bends.erase(w->bends.begin() + static_cast<std::ptrdiff_t>(index));
    RouteAgain(world, wire);
    return true;
}

void RemovePiece(pixie::World& world, pixie::Entity piece) {
    for (pixie::Entity wire : WiresOf(world, piece)) {
        RemoveWire(world, wire);
    }
    if (piece.Get<Piece>().kind == PieceKind::Chip) {
        DestroyChip(world, piece);
        return;
    }
    piece.Destroy();
}

int WireLanes(pixie::World& world, const Wire& wire) {
    if (!world.Registry().valid(wire.from) || !world.Registry().all_of<Piece>(wire.from)) {
        return 1;
    }
    return OutputLanes(world.Registry().get<Piece>(wire.from), wire.fromPin).count;
}

std::uint64_t LanesValue(const std::vector<bool>& outputs, Lanes lanes) {
    std::uint64_t value = 0;
    for (int k = 0; k < lanes.count && k < 64; ++k) {
        const std::size_t at = static_cast<std::size_t>(lanes.first + k);
        if (lanes.first + k >= 0 && at < outputs.size() && outputs[at]) {
            value |= std::uint64_t{1} << k;
        }
    }
    return value;
}

void RemoveWiresFrom(pixie::World& world, pixie::Entity piece, int first) {
    std::vector<pixie::Entity> doomed;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        if (wire.to == piece.Id() && wire.toPin >= first) {
            doomed.push_back(entity);
        }
    });
    for (pixie::Entity wire : doomed) {
        wire.Destroy();
    }
    MarkDirty(world, piece.Id());
}

void RemoveBusWires(pixie::World& world, pixie::Entity piece, int first) {
    const bool pack = piece.Get<Piece>().kind == PieceKind::Pack;
    std::vector<pixie::Entity> doomed;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire& wire) {
        const bool bus = pack ? wire.from == piece.Id() : wire.to == piece.Id();
        const bool cut = pack ? wire.to == piece.Id() && wire.toPin >= first : wire.from == piece.Id() && wire.fromPin >= first;
        if (bus || cut) {
            doomed.push_back(entity);
        }
    });
    for (pixie::Entity wire : doomed) {
        // A width edit also disconnects another piece. Wake that destination so it drops the old
        // arrived value instead of keeping it until an unrelated signal happens to change.
        RemoveWire(world, wire);
    }
    MarkDirty(world, piece.Id());
}

void DescribeWire(pixie::ComponentTypes& types) {
    types.Add<Wire>("Wire")
        .Field<&Wire::from>("from")
        .References("Piece")
        .Tooltip("The piece whose output the wire starts at.")
        .Field<&Wire::to>("to")
        .References("Piece")
        .Tooltip("The piece whose input the wire ends at.")
        .Field<&Wire::toPin>("toPin")
        .Label("input")
        .Tooltip("Which input of that piece, from 0 at the first.")
        .Range(0.0, 63.0, 1.0)
        .Field<&Wire::bends>("bends")
        .Tooltip("The points the wire's route passes through, in world units.")
        .Field<&Wire::fromPin>("fromPin")
        .Label("output")
        .Tooltip("Which output of the piece it starts at, from 0 at the first; most pieces have one.")
        .Range(0.0, 63.0, 1.0);
}
