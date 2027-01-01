#pragma once

// Wiring many outputs to many inputs with no two wires touching, spread along X: a crossbar laid out as
// a bus. The sources (In ports) stand in a column on the left, one row each; each source's row runs
// right, as far as its last tap. The sinks (the pieces whose inputs are fed) stand in a band below the
// rows, side by side, left to right:
//
//     D0 ──────┬─────────────┬──────
//     D1 ───┬──╂─────────┬───╂──────     ┬ a relay: a tap, the start of a column
//           │  │         │   │           ╂ a splitter: a column crossing a row
//           │  └─▷OR     │   └──▷OR
//           └────▷       └─────▷   ─┐    each gate fed by its own columns,
//                          ───────┐ │    its output down to a row of its own
//                                 └─┴──▶ Out ports, at the right
//
// - each link has a column of its own, just left of its sink: a relay on its source's row starts it;
// - the leftmost of a sink's columns feeds its lowest input, so a column's last run, along its input's
//   height, passes under the sink's other columns' ends;
// - a column that crosses a lower source's row goes through a splitter, each signal on its own channel
//   (rows left to right, columns top to bottom);
// - below the band each output a sink routes has a row of its own, the leftmost sink's the lowest,
//   along which it runs to an Out port at the right: so the rightmost sink's outputs are the chip's
//   first. A sink's outputs, top to bottom, take rows top to bottom; the lower one turns down nearer
//   the sink, so none crosses another.
//
// A sink that is an Out port has no body: its column runs down to its row and along it to the port.
// A source that is not an In port (a NOT of the input above it) stands a little right, kInvertX, so
// the wire into it can come down from the row above.
// Used by the builders of the encoder and the decoder (Codec.hpp).

#include "Rig.hpp"

#include "pixie/runtime/Name.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <map>
#include <span>
#include <vector>

namespace crossbar {

// Between source rows, between columns, and between the rows below the band.
inline constexpr double kRowPitch = 96.0;
inline constexpr double kColumnPitch = 128.0;
inline constexpr double kOutPitch = 48.0;
inline constexpr double kInvertX = 112.0;

// Source `source`'s output 0 into input `pin` of `sinks[sink]`.
struct Link {
    int source = 0;
    int sink = 0;
    int pin = 0;
};

// Where the builder may put what the crossbar does not: each sink's rows below the band, one per output
// it routes (an Out port sink's one), top to bottom, and where each of those outputs turns down; the
// middle of the Out ports at the right; and the top of the room below the sinks.
struct Layout {
    std::vector<std::vector<double>> rows;
    std::vector<std::vector<double>> turns;
    double portX = 0.0;
    double belowBand = 0.0;
};

inline Pin InputPin(pixie::Entity piece, int pin) {
    return GeometryOf(piece)->inputs[static_cast<std::size_t>(pin)];
}

// Where the leftmost of a piece's inputs ends: an OR's follow its curved back.
inline double InputsLeft(pixie::Entity piece) {
    const PieceGeometry geometry = *GeometryOf(piece);
    double left = 0.0;
    bool first = true;
    for (const Pin& pin : geometry.inputs) {
        left = first ? pin.end.x : std::min(left, pin.end.x);
        first = false;
    }
    return left;
}

// How far a piece reaches from its middle: right (its body or its output's end) and up or down.
inline pxVec2 Reach(pixie::Entity piece) {
    const PieceGeometry geometry = *GeometryOf(piece);
    pxVec2 reach(0.0, 0.0);
    for (const pxPoint corner : geometry.body) {
        reach.x = std::max(reach.x, corner.x - geometry.center.x);
        reach.y = std::max(reach.y, std::abs(corner.y - geometry.center.y));
    }
    for (const Pin& pin : geometry.outputs) {
        reach.x = std::max(reach.x, pin.end.x - geometry.center.x);
    }
    return reach;
}

inline void MoveTo(pixie::World& world, pixie::Entity piece, pxPoint at) {
    piece.Get<pixie::Transform2D>().position = at;
    world.ResetInterpolation(piece);
}

// Places the sources and the sinks and wires every link, as above. `sinks` are in their order along X,
// left to right; `routed` says how many of each one's outputs, from the top, get a row (none given:
// one each). Sources' outputs face right (In ports do); sinks' inputs face left.
inline Layout Build(pixie::World& world, std::span<const pixie::Entity> sources, std::span<const pixie::Entity> sinks,
                    std::vector<Link> links, std::vector<int> routed = {}) {
    if (routed.empty()) {
        routed.assign(sinks.size(), 1);
    }
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const bool port = sources[i].Get<Piece>().kind == PieceKind::In;
        MoveTo(world, sources[i], pxPoint(port ? 0.0 : kInvertX, static_cast<double>(i) * kRowPitch));
    }
    for (const pixie::Entity sink : sinks) {
        MoveTo(world, sink, pxPoint(0.0, 0.0));
    }
    // By sink, then from its lowest input up: the order of the columns, left to right.
    const auto pinY = [&](const Link& link) { return InputPin(sinks[static_cast<std::size_t>(link.sink)], link.pin).end.y; };
    std::sort(links.begin(), links.end(), [&](const Link& a, const Link& b) { return a.sink != b.sink ? a.sink < b.sink : pinY(a) > pinY(b); });
    const std::size_t count = links.size();
    const auto sourceY = [&](int source) { return GeometryOf(sources[static_cast<std::size_t>(source)])->outputs[0].end.y; };
    double sourceEnd = 0.0;
    for (const pixie::Entity source : sources) {
        sourceEnd = std::max(sourceEnd, GeometryOf(source)->outputs[0].end.x);
    }
    const double lastRow = static_cast<double>(sources.size() - 1) * kRowPitch;
    const auto isPort = [&](std::size_t sink) { return sinks[sink].Get<Piece>().kind == PieceKind::Out; };

    // The band: every sink's middle on one line, below the last row with room for its splitters.
    double tallest = 0.0;
    for (std::size_t s = 0; s < sinks.size(); ++s) {
        if (!isPort(s)) {
            tallest = std::max(tallest, Reach(sinks[s]).y);
        }
    }
    const double bandY = lastRow + 64.0 + tallest;

    Layout layout;
    layout.belowBand = bandY + tallest + 32.0;
    layout.rows.resize(sinks.size());
    layout.turns.resize(sinks.size());
    // The rightmost sink's rows the highest; a sink's top output the highest of its.
    int row = 0;
    for (std::size_t s = sinks.size(); s-- > 0;) {
        const int rowCount = isPort(s) ? 1 : routed[s];
        for (int k = 0; k < rowCount; ++k) {
            layout.rows[s].push_back(layout.belowBand + kOutPitch * static_cast<double>(++row));
        }
    }

    // Each sink's columns, then the sink just right of them.
    std::vector<double> column(count);
    double x = sourceEnd + kColumnPitch;
    double right = x;
    for (std::size_t s = 0; s < sinks.size(); ++s) {
        double last = x - kColumnPitch;
        for (std::size_t j = 0; j < count; ++j) {
            if (links[j].sink == static_cast<int>(s)) {
                column[j] = x;
                last = x;
                x += kColumnPitch;
            }
        }
        if (isPort(s)) {
            right = std::max(right, last);
            continue;
        }
        const double left = InputsLeft(sinks[s]);
        MoveTo(world, sinks[s], pxPoint(last + 48.0 - left, bandY));
        const double edge = sinks[s].Get<pixie::Transform2D>().position.x + Reach(sinks[s]).x;
        // Each routed output turns down kLead out of its pin, and 16 further for each one below it.
        const PieceGeometry geometry = *GeometryOf(sinks[s]);
        const int outputs = static_cast<int>(layout.rows[s].size());
        for (int k = 0; k < outputs && static_cast<std::size_t>(k) < geometry.outputs.size(); ++k) {
            layout.turns[s].push_back(geometry.outputs[static_cast<std::size_t>(k)].end.x + kLead + 16.0 * (outputs - 1 - k));
        }
        right = std::max(right, edge + kLead + 16.0 * outputs);
        x = std::max(x, edge + kLead + 16.0 * outputs + 96.0);
    }
    layout.portX = right + kColumnPitch;
    for (std::size_t s = 0; s < sinks.size(); ++s) {
        if (isPort(s)) {
            MoveTo(world, sinks[s], pxPoint(layout.portX, layout.rows[s][0]));
        }
    }

    // Where each source's row ends: at its last column.
    std::map<int, double> rowEnd;
    for (std::size_t j = 0; j < count; ++j) {
        rowEnd[links[j].source] = std::max(rowEnd[links[j].source], column[j]);
    }

    // A relay starts each column on its source's row, its output's lead ending at the column; a
    // splitter stands wherever a column crosses a lower source's row.
    std::vector<pixie::Entity> relay(count);
    std::map<std::pair<std::size_t, int>, pixie::Entity> splitter;
    for (std::size_t j = 0; j < count; ++j) {
        relay[j] = CreatePiece(world, PieceKind::Relay, pxPoint(column[j] - kRelayRadius - kStub - kLead, sourceY(links[j].source)));
        for (const auto& [source, end] : rowEnd) {
            if (sourceY(source) > sourceY(links[j].source) && column[j] < end) {
                splitter[{j, source}] = CreatePiece(world, PieceKind::Splitter, pxPoint(column[j], sourceY(source)));
            }
        }
    }

    // Each source's row: through its relays and splitters, left to right, on the splitters' first channel.
    for (const auto& [source, end] : rowEnd) {
        std::vector<std::pair<double, pixie::Entity>> nodes;
        for (std::size_t j = 0; j < count; ++j) {
            if (links[j].source == source) {
                nodes.emplace_back(relay[j].Get<pixie::Transform2D>().position.x, relay[j]);
            }
            if (const auto found = splitter.find({j, source}); found != splitter.end()) {
                nodes.emplace_back(column[j], found->second);
            }
        }
        std::sort(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        pixie::Entity previous = sources[static_cast<std::size_t>(source)];
        for (const auto& [at, node] : nodes) {
            CreateWire(world, previous, node, 0, {}, 0);
            previous = node;
        }
    }

    // Each column: down through its splitters' second channel, then into its sink: along its input's
    // height into a gate or a chip, along the sink's row into an Out port.
    for (std::size_t j = 0; j < count; ++j) {
        pixie::Entity previous = relay[j];
        int previousPin = 0;
        std::vector<int> below;
        for (const auto& [source, end] : rowEnd) {
            if (splitter.contains({j, source})) {
                below.push_back(source);
            }
        }
        std::sort(below.begin(), below.end(), [&](int a, int b) { return sourceY(a) < sourceY(b); });
        for (const int source : below) {
            const pixie::Entity node = splitter.at({j, source});
            CreateWire(world, previous, node, 1, {}, previousPin);
            previous = node;
            previousPin = 1;
        }
        const std::size_t s = static_cast<std::size_t>(links[j].sink);
        const double turn = isPort(s) ? layout.rows[s][0] : InputPin(sinks[s], links[j].pin).end.y;
        CreateWire(world, previous, sinks[s], links[j].pin, {pxPoint(column[j], turn)}, previousPin);
    }
    return layout;
}

// The wires at the top that touch a wire from another output: none when the crossbar did its job.
// With `report`, each pair is told on stderr: the pieces each wire joins, and its first point.
inline int Crossings(pixie::World& world, bool report = false) {
    std::vector<std::pair<const Wire*, const pixie::Path*>> wires;
    world.Each<const Wire, const pixie::Path>([&](pixie::Entity entity, const Wire& wire, const pixie::Path& path) {
        if (!entity.Has<Inside>()) {
            wires.emplace_back(&wire, &path);
        }
    });
    int touching = 0;
    for (std::size_t a = 0; a < wires.size(); ++a) {
        for (std::size_t b = a + 1; b < wires.size(); ++b) {
            const bool sameOutput = wires[a].first->from == wires[b].first->from && wires[a].first->fromPin == wires[b].first->fromPin;
            if (!sameOutput && PolylinesTouch(wires[a].second->points, wires[b].second->points)) {
                ++touching;
                if (report) {
                    const auto name = [&](entt::entity id) {
                        const auto* found = world.Registry().valid(id) ? world.Registry().try_get<pixie::Name>(id) : nullptr;
                        const auto* piece = world.Registry().valid(id) ? world.Registry().try_get<Piece>(id) : nullptr;
                        return (found != nullptr ? found->value : std::string("?")) + (piece != nullptr && !piece->label.empty() ? ":" + piece->label : "");
                    };
                    for (const std::size_t w : {a, b}) {
                        const Wire& wire = *wires[w].first;
                        const pxPoint first = wires[w].second->points.empty() ? pxPoint(0.0, 0.0) : wires[w].second->points.front();
                        std::fprintf(stderr, "%s%s.%d -> %s.%d at (%.0f, %.0f)", w == a ? "crossing: " : "  and ", name(wire.from).c_str(),
                                     wire.fromPin, name(wire.to).c_str(), wire.toPin, first.x, first.y);
                    }
                    std::fprintf(stderr, "\n");
                }
            }
        }
    }
    return touching;
}

} // namespace crossbar
