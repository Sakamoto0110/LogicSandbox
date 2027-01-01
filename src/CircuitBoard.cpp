#include "CircuitBoard.hpp"
#include "Chips.hpp"
#include "Wires.hpp"
#include "pixie/render/2d/Camera2D.hpp"
#include "pixie/runtime/World.hpp"
#include "pixie/runtime/Path.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <queue>
#include <limits>
#include <stdexcept>
#include <format>

namespace {
bool Front(pixie::Entity e) {
    if (!e.IsAlive() || !e.Has<Piece>()) return false;
    const auto& p = e.Get<Piece>();
    return p.kind == PieceKind::Pinpad || p.kind == PieceKind::Display8 ||
        (p.kind == PieceKind::Button && (p.label == "AC" || p.label == "compute")) ||
        (p.kind == PieceKind::Power && p.label == "SUB");
}
void Move(pixie::Entity e, pxPoint at, double scale) {
    const auto kind = e.Get<Piece>().kind;
    if (!IsBox(kind) && kind != PieceKind::Relay && kind != PieceKind::Splitter) scale *= kPieceSize / kSpritePixels;
    auto& inside = e.Get<Inside>();
    inside.position = at; inside.rotation = 0.0; inside.scale = {scale, scale};
    e.Get<pixie::Transform2D>() = LocalTransform(inside);
}
void CompactInterface(pixie::Entity e) {
    auto& p = e.Get<Piece>();
    if (p.kind == PieceKind::Display8) {
        p.height = 2.0 * FaceHalfSize(p).y;
        p.inputPositions.clear();
        for (int i = 0; i < InputCount(p.kind, p.inputs); ++i)
            p.inputPositions.push_back({-0.94 + 1.88 * (i + 0.5) / InputCount(p.kind, p.inputs), 1.0});
    } else if (p.kind == PieceKind::Pinpad) {
        p.height = 2.0 * FaceHalfSize(p).y;
        p.outputPositions.clear();
        for (int i = 0; i < OutputCount(p); ++i)
            p.outputPositions.push_back({1.0, -0.9 + 1.8 * (i + 0.5) / OutputCount(p)});
    }
}
pxVec2 Half(pixie::Entity e) {
    const auto geometry = GeometryOf(e.Get<Piece>(), LocalTransform(e.Get<Inside>()));
    return {(geometry.body[2].x - geometry.body[0].x) * 0.5, (geometry.body[2].y - geometry.body[0].y) * 0.5};
}
pxRect BodyBounds(pixie::Entity e, double margin = 0.0) {
    double l=1e30,t=1e30,r=-1e30,b=-1e30;
    for(const auto p:GeometryOf(e.Get<Piece>(),ChipLocalTransform(e)).body) {
        l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);
    }
    return {l-margin,t-margin,r-l+2*margin,b-t+2*margin};
}

// Orthogonal routing on a shared clearance grid. It affects authored bends only, never connectivity.
struct BoardRouter {
    static constexpr double step = 24.0;
    std::vector<pxRect> obstacles;
    double left = 0, top = 0;
    int width = 0, height = 0;
    std::vector<unsigned char> edges;
    explicit BoardRouter(const std::vector<pixie::Entity>& pieces) {
        double right = -1e30, bottom = -1e30; left = top = 1e30;
        for (const auto e : pieces) {
            const auto r=BodyBounds(e,6.0);
            left=std::min(left,r.x); top=std::min(top,r.y);
            right=std::max(right,r.x+r.width); bottom=std::max(bottom,r.y+r.height);
            const auto kind=e.Get<Piece>().kind;
            if(kind!=PieceKind::Relay && kind!=PieceKind::Splitter && kind!=PieceKind::In && kind!=PieceKind::Out) obstacles.push_back(r);
        }
        left=std::floor((left-144)/step)*step; top=std::floor((top-144)/step)*step;
        width=static_cast<int>(std::ceil((right+144-left)/step))+1;
        height=static_cast<int>(std::ceil((bottom+144-top)/step))+1;
        edges.resize(static_cast<std::size_t>(width)*height);
        for (int y=0; y<height; ++y) for(int x=0; x<width; ++x) {
            const int n=y*width+x;
            if(x+1<width && Clear(Point(n),Point(n+1))) { edges[n]|=1; edges[n+1]|=2; }
            if(y+1<height && Clear(Point(n),Point(n+width))) { edges[n]|=4; edges[n+width]|=8; }
        }
    }
    pxPoint Point(int n) const { return {left+(n%width)*step,top+(n/width)*step}; }
    bool Clear(pxPoint a, pxPoint b) const {
        for(const auto& r:obstacles) {
            if(std::abs(a.y-b.y)<1e-6) {
                if(a.y>r.y && a.y<r.y+r.height && std::max(a.x,b.x)>r.x && std::min(a.x,b.x)<r.x+r.width) return false;
            } else if(std::abs(a.x-b.x)<1e-6) {
                if(a.x>r.x && a.x<r.x+r.width && std::max(a.y,b.y)>r.y && std::min(a.y,b.y)<r.y+r.height) return false;
            } else return false;
        }
        return true;
    }
    struct Dock { int node=-1; pxPoint corner; };
    Dock Nearest(pxPoint at) const {
        Dock best; double distance=1e30;
        const int cx=static_cast<int>(std::round((at.x-left)/step)),cy=static_cast<int>(std::round((at.y-top)/step));
        for(int y=std::max(0,cy-4);y<=std::min(height-1,cy+4);++y)
          for(int x=std::max(0,cx-4);x<=std::min(width-1,cx+4);++x) {
            const int n=y*width+x; if(!edges[n]) continue;
            const auto p=Point(n); const double d=std::abs(at.x-p.x)+std::abs(at.y-p.y);
            if(d>=distance) continue;
            for(const auto corner:{pxPoint(at.x,p.y),pxPoint(p.x,at.y)})
                if(Clear(at,corner)&&Clear(corner,p)) { best={n,corner};distance=d;break; }
          }
        return best;
    }
    std::vector<pxPoint> Route(const Pin& from,const Pin& to) const {
        const auto start=from.end+from.out*kLead, finish=to.end+to.out*kLead;
        if (Clear(from.end,start) && Clear(start,{finish.x,start.y}) && Clear({finish.x,start.y},finish) && Clear(finish,to.end))
            return {start,{finish.x,start.y},finish};
        const auto a=Nearest(start),b=Nearest(finish);
        if(a.node<0||b.node<0) {
            const auto at=a.node<0?start:finish; std::string detail=std::format("Routing dock ({:.1f},{:.1f})",at.x,at.y);
            for(const auto& r:obstacles) if(at.x>r.x&&at.x<r.x+r.width&&at.y>r.y&&at.y<r.y+r.height)
                detail+=std::format(" inside [{:.1f},{:.1f},{:.1f},{:.1f}]",r.x,r.y,r.width,r.height);
            throw std::runtime_error(detail);
        }
        const auto heuristic=[&](int n) { const auto p=Point(n),q=Point(b.node);return std::abs(p.x-q.x)+std::abs(p.y-q.y); };
        std::vector<double> distance(edges.size(),std::numeric_limits<double>::infinity());
        std::vector<int> previous(edges.size(),-1);
        using Entry=std::pair<double,int>;
        std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
        distance[a.node]=0; queue.push({heuristic(a.node),a.node});
        while(!queue.empty()) {
            const auto [score,n]=queue.top();queue.pop();
            if(score>distance[n]+heuristic(n)+1e-6) continue;
            if(n==b.node) break;
            const int next[]={n+1,n-1,n+width,n-width};
            for(int d=0;d<4;++d) if(edges[n]&(1<<d)) {
                const int m=next[d]; const double cost=distance[n]+step;
                if(cost<distance[m]) { distance[m]=cost;previous[m]=n;queue.push({cost+heuristic(m),m}); }
            }
        }
        if(!std::isfinite(distance[b.node])) throw std::runtime_error("No route between board connectors");
        std::vector<pxPoint> middle;
        for(int n=b.node;n!=-1;n=previous[n]) middle.push_back(Point(n));
        std::reverse(middle.begin(),middle.end());
        std::vector<pxPoint> result={start,a.corner};
        result.insert(result.end(),middle.begin(),middle.end());result.push_back(b.corner);result.push_back(finish);
        // Save only turns, reducing package size and subsequent route/presentation work.
        std::vector<pxPoint> turns;
        for(const auto p:result) {
            if(!turns.empty() && std::hypot(p.x-turns.back().x,p.y-turns.back().y)<1e-6) continue;
            while(turns.size()>1) {
                const auto x=turns[turns.size()-2],y=turns.back();
                if(std::abs((y.x-x.x)*(p.y-y.y)-(y.y-x.y)*(p.x-y.x))>1e-6) break;
                turns.pop_back();
            }
            turns.push_back(p);
        }
        return turns;
    }
};

bool ExpandedBoard(pixie::Entity e) {
    const auto* c = e.TryGet<Chip>();
    return c && c->board && c->revealed;
}

void Displace(pixie::World& world, pixie::Entity e, pxVec2 offset) {
    const auto* previous = e.TryGet<BoardDisplacement>();
    const auto old = previous ? previous->offset : pxVec2(0.0,0.0);
    if (offset.x == old.x && offset.y == old.y) return;
    if (offset.x == 0.0 && offset.y == 0.0) world.Registry().remove<BoardDisplacement>(e.Id());
    else world.Registry().get_or_emplace<BoardDisplacement>(e.Id()).offset = offset;
    auto& transform = e.Get<pixie::Transform2D>();
    if (const auto* in = e.TryGet<Inside>()) transform = Compose(ContentTransform(world.Wrap(in->chip)), ChipLocalTransform(e));
    else transform.position = transform.position + offset - old;
    for (auto id = e.Id(); id != entt::null; id = ChipOf(world,id))
        if (auto* c = world.Registry().try_get<Chip>(id)) c->placed = false;
    world.ResetInterpolation(e);
}

// Give expanded boards room for their bodies and connector leads. Restore the compact authored
// placement on every toggle, then find the closest clear placement of each affected neighbour.
void ClearBoardSpace(pixie::World& world, std::vector<pixie::Entity> pieces, bool expanded) {
    for (const auto e : pieces) Displace(world,e,{0.0,0.0});
    if (!expanded) { PlaceContents(world,nullptr); return; }
    std::sort(pieces.begin(),pieces.end(),[](pixie::Entity a,pixie::Entity b) {
        if (ExpandedBoard(a) != ExpandedBoard(b)) return ExpandedBoard(a);
        return entt::to_integral(a.Id()) < entt::to_integral(b.Id());
    });
    struct Occupied { pxRect body; bool expanded, moved; };
    std::vector<Occupied> placed;
    for (const auto e : pieces) {
        const auto base = BodyBounds(e);
        const bool open = ExpandedBoard(e);
        using Position = std::pair<double,double>;
        using Candidate = std::pair<double,Position>;
        std::priority_queue<Candidate,std::vector<Candidate>,std::greater<Candidate>> candidates;
        std::set<Position> visited;
        const auto add = [&](double x,double y) {
            if (visited.emplace(x,y).second) candidates.push({x*x+y*y,{x,y}});
        };
        add(0,0);
        pxVec2 offset(0.0,0.0);
        bool found = false;
        for (int attempt = 0; attempt < 4096 && !candidates.empty(); ++attempt) {
            const auto [cost,at] = candidates.top(); candidates.pop();
            (void)cost;
            const pxRect body(base.x+at.first,base.y+at.second,base.width,base.height);
            bool blocked = false;
            for (const auto& other : placed) {
                // Existing overlaps between unrelated compact pieces are outside this operation.
                if (!open && !other.expanded && !other.moved && at.first == 0 && at.second == 0) continue;
                const double gap = open || other.expanded ? 80.0 : 12.0;
                const auto r = other.body;
                if (body.x+body.width <= r.x-gap || body.x >= r.x+r.width+gap ||
                    body.y+body.height <= r.y-gap || body.y >= r.y+r.height+gap) continue;
                add(r.x-gap-base.width-base.x,at.second);
                add(r.x+r.width+gap-base.x,at.second);
                add(at.first,r.y-gap-base.height-base.y);
                add(at.first,r.y+r.height+gap-base.y);
                blocked = true;
                break;
            }
            if (!blocked) { offset = {at.first,at.second}; found = true; break; }
        }
        if (!found) {
            double right = base.x;
            for (const auto& other : placed) right = std::max(right,other.body.x+other.body.width+80.0);
            offset = {right-base.x,0.0};
        }
        Displace(world,e,offset);
        placed.push_back({{base.x+offset.x,base.y+offset.y,base.width,base.height},open,offset.x != 0 || offset.y != 0});
    }
    PlaceContents(world,nullptr);
}

// A board's box grows when revealed. Rebuild only blocked routes on its surrounding level,
// without replacing the player's bends or changing the circuit's electrical state.
void RefreshBoardWireRoutes(pixie::World& world, pixie::Entity board) {
    const auto* inside = board.TryGet<Inside>();
    const auto parent = inside ? inside->chip : entt::null;
    const auto sameLevel = [&](pixie::Entity e) {
        const auto* in = e.TryGet<Inside>();
        return (in ? in->chip : entt::null) == parent;
    };
    std::vector<pixie::Entity> pieces, wires;
    bool expanded = false;
    world.Each<const Piece>([&](pixie::Entity e, const Piece&) {
        if (!sameLevel(e)) return;
        pieces.push_back(e);
        const auto* c = e.TryGet<Chip>();
        expanded = expanded || (c && c->board && c->revealed);
    });
    ClearBoardSpace(world,pieces,expanded);
    world.Each<const Wire>([&](pixie::Entity e, const Wire&) {
        if (!sameLevel(e)) return;
        world.Registry().remove<BoardWireRoute>(e.Id());
        RouteAgain(world, e);
        wires.push_back(e);
    });
    if (expanded && !wires.empty()) {
        const BoardRouter router(pieces);
        for (const auto e : wires) {
            const auto& path = e.Get<pixie::Path>();
            bool blocked = false;
            for (std::size_t i = 1; i < path.points.size(); ++i)
                blocked = blocked || !router.Clear(path.points[i-1], path.points[i]);
            if (!blocked) continue;
            const auto& wire = e.Get<Wire>();
            const auto from = world.Wrap(wire.from), to = world.Wrap(wire.to);
            const auto a = GeometryOf(from.Get<Piece>(), ChipLocalTransform(from));
            const auto b = GeometryOf(to.Get<Piece>(), ChipLocalTransform(to));
            try {
                auto bends = router.Route(a.outputs.at(wire.fromPin), b.inputs.at(wire.toPin));
                e.Add<BoardWireRoute>(BoardWireRoute{std::move(bends), wire.bends});
                RouteAgain(world, e);
            } catch (const std::runtime_error&) {
                // An already overlapping component may leave no physical exit for its pins.
                // Keep its authored route usable rather than failing the gear interaction.
            }
        }
    }
}

}

bool LayoutCalculatorBoard(pixie::World& world, pixie::Entity chip) {
    if (!chip.Has<Chip>()) return false;
    std::vector<pixie::Entity> pieces, wires;
    std::map<entt::entity, pixie::Entity> byId;
    for (const auto e : ContentsOf(world, chip)) {
        if (e.Get<Inside>().chip != chip.Id()) continue;
        if (e.Has<Piece>()) { pieces.push_back(e); byId.emplace(e.Id(), e); }
        else if (e.Has<Wire>()) wires.push_back(e);
    }
    const auto named = [&](PieceKind kind, const std::string& label) {
        return std::any_of(pieces.begin(), pieces.end(), [&](pixie::Entity e) { return e.Get<Piece>().kind == kind && e.Get<Piece>().label == label; });
    };
    if (!named(PieceKind::Button, "AC") || !named(PieceKind::Display8, "entry") || !named(PieceKind::Display8, "=")) return false;
    std::set<entt::entity> anchors;
    for (const auto e : pieces) {
        if (!Front(e)) continue;
        CompactInterface(e);
        const auto& p = e.Get<Piece>();
        pxPoint at(-1100, -240);
        double scale = 1.0;
        if (p.kind == PieceKind::Display8) {
            at = p.label == "entry" ? pxPoint(-200, -340) : p.label == "A" ? pxPoint(1100, -340)
                : p.label == "B" ? pxPoint(-200, 120) : pxPoint(1100, 120);
        } else if (p.label == "AC") { at = {-1100, 30}; scale = 1.6; }
        else if (p.label == "SUB") { at = {-1100, 150}; scale = 1.6; }
        else if (p.label == "compute") { at = {-1100, 270}; scale = 1.6; }
        Move(e, at, scale); anchors.insert(e.Id());
    }
    for (const auto e : pieces) {
        if (!e.Has<Chip>()) continue;
        const auto& name = e.Get<Chip>().name;
        std::string role = name;
        if (name == "slot") {
            for (const auto wire : wires) {
                const auto& w = wire.Get<Wire>();
                if (w.from == e.Id() && byId.contains(w.to)) {
                    const auto& label = byId.at(w.to).Get<Piece>().label;
                    if (label.starts_with("A")) { role = "slot A"; break; }
                    if (label.starts_with("B")) { role = "slot B"; break; }
                }
            }
        } else if (name == "bcd 9 to 7 segment") {
            for (const auto wire : wires) {
                const auto& w = wire.Get<Wire>();
                if (w.from == e.Id() && byId.contains(w.to) && byId.at(w.to).Get<Piece>().kind == PieceKind::Display8) {
                    role += " " + byId.at(w.to).Get<Piece>().label; break;
                }
            }
        }
        const std::map<std::string, pxPoint> sites = {
            {"encoder 10 to 4", {-1100, 1000}}, {"digits 9", {-400, 1000}}, {"accumulator", {300, 1000}}, {"control", {1000, 1000}},
            {"slot A", {-1100, 1550}}, {"slot B", {-400, 1550}}, {"add or subtract 32", {300, 1550}}, {"result register", {1000, 1550}},
            {"magnitude 32", {1000, 2100}}, {"binary to bcd 32", {1000, 2650}}, {"bcd 10 to 7 segment", {300, 2650}},
            {"bcd 9 to 7 segment entry", {-1100, 2100}}, {"bcd 9 to 7 segment A", {-400, 2100}}, {"bcd 9 to 7 segment B", {300, 2100}}
        };
        const auto site = sites.find(role);
        if (site == sites.end()) continue;
        auto& box = e.Get<Piece>();
        box.inputPositions.clear(); box.outputPositions.clear();
        for (int i = 0; i < box.inputs; ++i) box.inputPositions.push_back({-1.0, -0.9 + 1.8 * (i + 0.5) / box.inputs});
        for (int i = 0; i < box.outputs; ++i) box.outputPositions.push_back({1.0, -0.9 + 1.8 * (i + 0.5) / box.outputs});
        ResizeChip(world, e, 260.0, 240.0);
        Move(e, site->second, 0.8); anchors.insert(e.Id());
    }
    // Bit indicators sit at the actual output pins of the chip that drives them.
    for (const auto e : pieces) {
        if (e.Get<Piece>().kind != PieceKind::Relay) continue;
        for (const auto wire : wires) {
            const auto& w = wire.Get<Wire>();
            if (w.to != e.Id() || !anchors.contains(w.from)) continue;
            const auto source = byId.at(w.from);
            const auto geometry = GeometryOf(source.Get<Piece>(), LocalTransform(source.Get<Inside>()));
            if (w.fromPin < 0 || static_cast<std::size_t>(w.fromPin) >= geometry.outputs.size()) continue;
            Move(e, geometry.outputs[static_cast<std::size_t>(w.fromPin)].end + pxVec2(70, 0), 0.16);
            anchors.insert(e.Id()); break;
        }
    }
    // Physical bus adapters and small control gates follow their neighbouring functional blocks.
    std::vector<pxRect> occupied;
    for (const auto e : pieces) if (anchors.contains(e.Id())) {
        occupied.push_back(BodyBounds(e,40.0));
    }
    for (const auto e : pieces) {
        if (anchors.contains(e.Id())) continue;
        const auto kind = e.Get<Piece>().kind;
        if (kind == PieceKind::Pack || kind == PieceKind::Unpack) {
            auto& p = e.Get<Piece>(); p.height = 200.0;
            p.inputPositions.clear(); p.outputPositions.clear();
            for (int i = 0; i < InputPins(p); ++i) p.inputPositions.push_back({-1.0, -0.9 + 1.8 * (i + 0.5) / InputPins(p)});
            for (int i = 0; i < OutputPins(p); ++i) p.outputPositions.push_back({1.0, -0.9 + 1.8 * (i + 0.5) / OutputPins(p)});
        }
        pxPoint target(-1500, 1000);
        for (const auto wire : wires) {
            const auto& w = wire.Get<Wire>();
            if (w.from == e.Id() && anchors.contains(w.to)) {
                const auto next = byId.at(w.to);
                target = next.Get<Inside>().position - pxVec2(Half(next).x + 220, 0); break;
            }
            if (w.to == e.Id() && anchors.contains(w.from)) {
                const auto previous = byId.at(w.from);
                target = previous.Get<Inside>().position + pxVec2(Half(previous).x + 220, 0);
            }
        }
        Move(e, target, kind == PieceKind::Pack || kind == PieceKind::Unpack ? 0.65 : 1.0);
        const auto half = Half(e);
        for (int attempt = 0; attempt < 80; ++attempt) {
            Move(e,target,kind == PieceKind::Pack || kind == PieceKind::Unpack ? 0.65 : 1.0);
            const auto box=BodyBounds(e,32.0);
            const bool collision = std::any_of(occupied.begin(), occupied.end(), [&](const pxRect& other) {
                return box.x < other.x + other.width && box.x + box.width > other.x && box.y < other.y + other.height && box.y + box.height > other.y;
            });
            if (!collision) { occupied.push_back(box); break; }
            target.y += std::max(64.0, 2.0 * half.y + 48.0);
        }
        Move(e, target, kind == PieceKind::Pack || kind == PieceKind::Unpack ? 0.65 : 1.0);
    }
    auto& board = chip.Get<Chip>();
    board.board = true; board.contentScale = 1.0; board.contentCenter = {0, 0}; board.placed = false;
    const BoardRouter router(pieces);
    for (const auto wire : wires) {
        auto& w=wire.Get<Wire>();
        const auto source=byId.at(w.from),destination=byId.at(w.to);
        const auto a=GeometryOf(source.Get<Piece>(),LocalTransform(source.Get<Inside>()));
        const auto b=GeometryOf(destination.Get<Piece>(),LocalTransform(destination.Get<Inside>()));
        try { w.bends=router.Route(a.outputs.at(w.fromPin),b.inputs.at(w.toPin)); }
        catch(const std::exception& error) {
            throw std::runtime_error(std::format("{}: {} pin {} ({:.1f},{:.1f}) -> {} pin {} ({:.1f},{:.1f})", error.what(),
                source.Get<Piece>().label,w.fromPin,a.outputs.at(w.fromPin).end.x,a.outputs.at(w.fromPin).end.y,
                destination.Get<Piece>().label,w.toPin,b.inputs.at(w.toPin).end.x,b.inputs.at(w.toPin).end.y));
        }
        RouteAgain(world,wire);
    }
    double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
    for (const auto e : pieces) for (const auto p : GeometryOf(e.Get<Piece>(), LocalTransform(e.Get<Inside>())).body) {
        left = std::min(left, p.x); top = std::min(top, p.y); right = std::max(right, p.x); bottom = std::max(bottom, p.y);
    }
    board.contentCenter = {(left + right) * 0.5, (top + bottom) * 0.5};
    chip.Get<Piece>().width = right - left + 192; chip.Get<Piece>().height = bottom - top + 192;
    chip.Get<pixie::Transform2D>().position = board.contentCenter;
    PlaceContents(world, nullptr);
    RevealCircuitBoard(world, chip, false);
    return true;
}

bool IsBoardControl(pixie::Entity piece) { return Front(piece); }

void RevealCircuitBoard(pixie::World& world, pixie::Entity chip, bool revealed) {
    if (!chip.Has<Chip>() || !chip.Get<Chip>().board) return;
    double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
    for (const auto e : ContentsOf(world, chip)) {
        if (!e.Has<Piece>() || e.Get<Inside>().chip != chip.Id() || (!revealed && !Front(e))) continue;
        for (const auto p : GeometryOf(e.Get<Piece>(), LocalTransform(e.Get<Inside>())).body) {
            left = std::min(left,p.x); top = std::min(top,p.y); right = std::max(right,p.x); bottom = std::max(bottom,p.y);
        }
    }
    if (left > right) return;
    auto& c = chip.Get<Chip>();
    const pxPoint center((left+right)*0.5,(top+bottom)*0.5);
    auto& transform = chip.Get<pixie::Transform2D>();
    const auto moved = BoxPoint(transform, { (center.x - c.contentCenter.x) * c.contentScale, (center.y - c.contentCenter.y) * c.contentScale });
    if (auto* inside = chip.TryGet<Inside>()) {
        const auto parent = world.Wrap(inside->chip);
        inside->position = BoxLocal(ContentTransform(parent), moved);
        if (const auto* displacement = chip.TryGet<BoardDisplacement>()) inside->position = inside->position - displacement->offset;
    }
    transform.position = moved;
    c.contentCenter = center;
    chip.Get<Piece>().width = (right-left+160)*c.contentScale;
    chip.Get<Piece>().height = (bottom-top+160)*c.contentScale;
    RevealChip(world,chip,revealed);
    PlaceContents(world,nullptr);
    world.ResetInterpolation(chip);
    RefreshBoardWireRoutes(world, chip);
}

pixie::Entity TopCircuitBoard(pixie::World& world) {
    pixie::Entity found; int count=0;
    world.Each<const Chip>([&](pixie::Entity e, const Chip& c) { if (c.board && !e.Has<Inside>()) { found=e; ++count; } });
    return count==1 ? found : pixie::Entity{};
}

bool FrameCircuitBoard(pixie::World& world, pixie::Camera2D& camera, pixie::Entity chip, bool overview) {
    if (!chip.Has<Chip>() || !chip.Get<Chip>().board) return false;
    PlaceContents(world, nullptr);
    overview = overview && (chip.Get<Chip>().revealed || ViewedChip(world) == chip.Id());
    double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
    for (const auto e : ContentsOf(world, chip)) {
        if (!e.Has<Piece>() || e.Get<Inside>().chip != chip.Id() || (!overview && !Front(e))) continue;
        const auto shape=GeometryOf(e);
        for (const auto p : shape->body) { left = std::min(left, p.x); top = std::min(top, p.y); right = std::max(right, p.x); bottom = std::max(bottom, p.y); }
    }
    if (left > right) return false;
    const auto view = camera.Viewport();
    const pxRect clear(112, 86, std::max(320.0, view.width - 420.0), std::max(240.0, view.height - 180.0));
    const double zoom = std::min(1.0, std::min(clear.width / (right - left + 128), clear.height / (bottom - top + 128)));
    camera.SetZoom(zoom);
    camera.SetCenter({(left + right) * 0.5 + (view.width * 0.5 - clear.x - clear.width * 0.5) / zoom,
        (top + bottom) * 0.5 + (view.height * 0.5 - clear.y - clear.height * 0.5) / zoom});
    return true;
}

void RoutePhysicalLevel(pixie::World& world,pixie::Entity chip) {
    PlaceContents(world,nullptr);
    std::vector<pixie::Entity> pieces,wires;
    for(const auto e:ContentsOf(world,chip)) if(e.Get<Inside>().chip==chip.Id()) {
        if(e.Has<Piece>()) pieces.push_back(e); else if(e.Has<Wire>()) wires.push_back(e);
    }
    const BoardRouter router(pieces);
    for(const auto e:wires) {
        auto& w=e.Get<Wire>();
        const auto from=world.Wrap(w.from),to=world.Wrap(w.to);
        const auto a=GeometryOf(from.Get<Piece>(),ChipLocalTransform(from));
        const auto b=GeometryOf(to.Get<Piece>(),ChipLocalTransform(to));
        try { w.bends=router.Route(a.outputs.at(w.fromPin),b.inputs.at(w.toPin)); }
        catch(const std::exception& error) { throw std::runtime_error(std::format("{}: {} -> {}",error.what(),from.Get<Piece>().label,to.Get<Piece>().label)); }
        RouteAgain(world,e);
    }
}

bool FrameCircuitOverview(pixie::World& world,pixie::Camera2D& camera) {
    double l=1e30,t=1e30,r=-1e30,b=-1e30;
    for(const auto id:world.Registry().view<const Piece,const pixie::Transform2D>(entt::exclude<Inside>)) {
        const auto shape=GeometryOf(world.Wrap(id));
        for(const auto p:shape->body) {l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);}
    }
    if(l>r) return false;
    // Leave space for the palette, simulation controls, lesson readout and the two help lines.
    const auto v = camera.Viewport();
    const pxRect clear(98, 68, std::max(200.0, v.width - 284.0), std::max(140.0, v.height - 146.0));
    const double z = std::min(1.25, std::min(clear.width / (r - l + 92), clear.height / (b - t + 96)));
    camera.SetZoom(z);
    camera.SetCenter({(l + r) * 0.5 + (v.width * 0.5 - clear.x - clear.width * 0.5) / z,
                      (t + b) * 0.5 + (v.height * 0.5 - clear.y - clear.height * 0.5) / z});
    return true;
}
