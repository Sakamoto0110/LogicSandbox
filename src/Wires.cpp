#include "Wires.hpp"

#include "Chips.hpp"

#include "pixie/runtime/ComponentTypes.hpp"
#include "pixie/runtime/Path.hpp"
#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"
#include "pixie/runtime/World.hpp"

#include <algorithm>
#include <cmath>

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
        if (const auto* inside = piece.TryGet<Inside>()) {
            return GeometryOf(piece.Get<Piece>(), LocalTransform(*inside));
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
        if (auto* state = world.Registry().try_get<PieceState>(piece)) {
            state->dirty = true;
        }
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
    case WireProblem::Crosses:
        return "Wires cannot cross or overlap; add bends to go around.";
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

std::optional<PieceGeometry> GeometryOf(pixie::Entity piece) {
    if (!piece.IsAlive() || !piece.Has<Piece>() || !piece.Has<pixie::Transform2D>()) {
        return std::nullopt;
    }
    return GeometryOf(piece.Get<Piece>(), piece.Get<pixie::Transform2D>());
}

WireProblem CheckWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin,
                      std::span<const pxPoint> route, pixie::Entity ignore, int fromPin) {
    if (from.Id() == to.Id()) {
        return WireProblem::ToItself;
    }
    if (!InputOf(to, toPin)) {
        return WireProblem::NoSuchInput;
    }
    WireProblem problem = WireProblem::None;
    world.Each<const Wire, const pixie::Path>([&](pixie::Entity other, const Wire& wire, const pixie::Path& path) {
        if (problem != WireProblem::None || (ignore.IsAlive() && other.Id() == ignore.Id()) || other.Has<Inside>()) {
            return;
        }
        if (wire.to == to.Id() && wire.toPin == toPin) {
            problem = WireProblem::InputTaken;
        } else if ((wire.from != from.Id() || wire.fromPin != fromPin) && PolylinesTouch(route, path.points)) {
            problem = WireProblem::Crosses;
        }
    });
    return problem;
}

pixie::Entity CreateWire(pixie::World& world, pixie::Entity from, pixie::Entity to, int toPin, std::vector<pxPoint> bends,
                         int fromPin) {
    pixie::Entity entity = world.Create("wire");
    entity.Add<pixie::Transform2D>();
    pixie::Path& path = entity.Add<pixie::Path>();
    path.width = 3.0;
    path.cornerRadius = 8.0;
    path.color = kLow;
    path.fillColor = kLow;
    path.fill = 0.0;
    entity.Add<Wire>(Wire{from.Id(), to.Id(), toPin, std::move(bends), fromPin});
    WireState& state = entity.Add<WireState>();
    if (const auto* source = from.TryGet<PieceState>(); source != nullptr && fromPin >= 0 &&
                                                         static_cast<std::size_t>(fromPin) < source->outputs.size()) {
        state.sent = source->outputs[static_cast<std::size_t>(fromPin)];
    }
    state.front = 0.0;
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
    path->points = RouteWire(*from, wire->bends, *to);
    return true;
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

void RouteAllWires(pixie::World& world, bool removeBroken, bool inside) {
    std::vector<pixie::Entity> broken;
    world.Each<const Wire>([&](pixie::Entity entity, const Wire&) {
        if (!inside && entity.Has<Inside>()) {
            return;
        }
        if (!RouteAgain(world, entity) && removeBroken) {
            broken.push_back(entity);
        }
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
