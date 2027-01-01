#include "Check.hpp"
#include <numbers>
#include "Rig.hpp"
#include "Chips.hpp"
#include "CircuitBoard.hpp"
#include "Library.hpp"

namespace {
struct BoardFixture {
    pixie::Entity pad, ac, sub, compute, entry, result, wire, chip;
    explicit BoardFixture(Rig& rig) {
        pad = CreatePiece(rig.world, PieceKind::Pinpad, {-400, 0});
        ac = CreatePiece(rig.world, PieceKind::Button, {-200, 0}); ac.Get<Piece>().label = "AC";
        sub = CreatePiece(rig.world, PieceKind::Power, {-200, 80}); sub.Get<Piece>().label = "SUB";
        compute = CreatePiece(rig.world, PieceKind::Button, {-200, 160}); compute.Get<Piece>().label = "compute";
        entry = CreatePiece(rig.world, PieceKind::Display8, {100, 0}); entry.Get<Piece>().label = "entry"; entry.Get<Piece>().inputs = 7;
        result = CreatePiece(rig.world, PieceKind::Display8, {100, 200}); result.Get<Piece>().label = "="; result.Get<Piece>().inputs = 7;
        wire = CreateWire(rig.world, sub, entry, 0, {});
        chip = MakeChip(rig.world, std::vector{pad, ac, sub, compute, entry, result, wire}, "board fixture", {0, 0});
        rig.Run(1);
    }
};
bool Near(pxPoint a, pxPoint b) { return std::abs(a.x - b.x) < 1e-7 && std::abs(a.y - b.y) < 1e-7; }
}

TEST(CircuitBoardUsesRealPositionsConnectorsAndUnchangedSignals) {
    Rig rig;
    BoardFixture f(rig);
    const auto before = f.wire.Get<WireState>();
    const auto from = f.wire.Get<Wire>().from, to = f.wire.Get<Wire>().to;
    CHECK(LayoutCalculatorBoard(rig.world, f.chip));
    CHECK(f.chip.Get<Chip>().board && f.chip.Get<Chip>().device);
    for (const auto e : {f.pad, f.ac, f.entry, f.result, f.sub, f.compute}) {
        CHECK(e.Get<Inside>().shown && !e.Get<Inside>().onFace);
        CHECK(Near(e.Get<pixie::Transform2D>().position, Compose(ContentTransform(f.chip), LocalTransform(e.Get<Inside>())).position));
    }
    CHECK(f.wire.Get<Wire>().from == from && f.wire.Get<Wire>().to == to);
    CHECK(f.wire.Get<WireState>().sent == before.sent && f.wire.Get<WireState>().arrived == before.arrived);
    CHECK(f.wire.Get<WireState>().pending.size() == before.pending.size());
    const auto& path = f.wire.Get<pixie::Path>();
    CHECK(path.visible);
    CHECK(Near(BoxPoint(f.wire.Get<pixie::Transform2D>(), path.points.front()), GeometryOf(f.sub)->outputs[0].end));
    CHECK(Near(BoxPoint(f.wire.Get<pixie::Transform2D>(), path.points.back()), GeometryOf(f.entry)->inputs[0].end));
    CHECK(GeometryOf(f.entry)->inputs[0].out.y > 0.9);
}

TEST(CircuitBoardOperatesItsOwnPhysicalControlsWithoutNumberForwarding) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    BoardFixture f(rig);
    CHECK(LayoutCalculatorBoard(rig.world, f.chip));
    CHECK(FrameCircuitBoard(rig.world, rig.camera, f.chip));
    const auto zoom = rig.camera.Zoom();
    rig.Click(rig.Screen(BoxPoint(f.pad.Get<pixie::Transform2D>(), PinpadKey(5).center)));
    CHECK(f.pad.Get<PieceState>().presses.size() == 1 && f.pad.Get<PieceState>().presses.front() == 5);
    rig.Click(rig.Screen(f.ac.Get<pixie::Transform2D>().position));
    CHECK(f.ac.Get<PieceState>().level);
    const bool old = f.sub.Get<Piece>().on;
    rig.Click(rig.Screen(f.sub.Get<pixie::Transform2D>().position));
    CHECK(f.sub.Get<Piece>().on != old);
    rig.Press(pixie::Key::Home);
    CHECK(rig.camera.Zoom() <= zoom);
    rig.Press(pixie::Key::End);
    CHECK(std::abs(rig.camera.Zoom() - zoom) < 1e-9);
    CHECK(!rig.Game().GetPanel().Focus());
}

TEST(CircuitBoardPortableReloadKeepsPhysicalLayoutAndWireConnections) {
    Rig rig;
    BoardFixture f(rig);
    CHECK(LayoutCalculatorBoard(rig.world, f.chip));
    const auto file = SavesFolder("LogicSandbox") / "bundles" / "board-fixture.json";
    CHECK(SaveChipDocument(rig.world, rig.types, f.chip, "board fixture", file, false).ok);
    Rig loaded;
    const auto chips = PlaceTemplate(loaded.world, loaded.types, file, {0, 0});
    CHECK(chips.size() == 1);
    if (chips.empty()) return;
    const auto copy = chips.front();
    CHECK(copy.Get<Chip>().board && copy.Get<Chip>().device);
    CHECK(copy.Get<Piece>().width == f.chip.Get<Piece>().width && copy.Get<Piece>().height == f.chip.Get<Piece>().height);
    CHECK(copy.Get<Chip>().contentScale == 1.0 && copy.Get<Chip>().contentCenter == f.chip.Get<Chip>().contentCenter);
    int controls = 0, wires = 0;
    for (const auto e : ContentsOf(loaded.world, copy)) {
        if (e.Get<Inside>().chip != copy.Id()) continue;
        CHECK(e.Get<Inside>().shown && !e.Get<Inside>().onFace);
        if (e.Has<Piece>()) ++controls;
        else if (e.Has<Wire>()) {
            ++wires;
            const auto& w = e.Get<Wire>();
            CHECK(Near(BoxPoint(e.Get<pixie::Transform2D>(), e.Get<pixie::Path>().points.back()), GeometryOf(loaded.world.Wrap(w.to))->inputs[static_cast<std::size_t>(w.toPin)].end));
        }
    }
    CHECK(controls == 6 && wires == 1);
    std::filesystem::remove(file);
}

TEST(CircuitBoardPlayerPanelDefaultsToSimulatorControlsOnly) {
    Panel panel;
    CHECK(!panel.NumberToolsVisible());
    Rig rig;
    pixie::Input input;
    const auto r = Panel::ComputeRect();
    input.SetCursor({r.x + r.width * 0.5, r.y + r.height * 0.5}); input.SetMouseButton(0, true);
    std::string said;
    CHECK(!panel.Update(rig.world, input, {1280, 720}, said));
    CHECK(!panel.Focus() && said.empty());
}

TEST(CircuitBoardGearTogglesBackendWithoutMovingControlsOrChangingSignals) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    BoardFixture f(rig);
    CHECK(LayoutCalculatorBoard(rig.world,f.chip));
    const auto hidden = CreatePiece(rig.world,PieceKind::Buf,{0,0});
    hidden.Add<Inside>(Inside{f.chip.Id(),-1,{0,1700},0.0,{0.25,0.25}});
    const auto wire = CreateWire(rig.world,f.ac,hidden,0,{});
    wire.Add<Inside>(Inside{f.chip.Id(),-1});
    RevealCircuitBoard(rig.world,f.chip,false);
    rig.Run(1);
    FrameCircuitBoard(rig.world,rig.camera,f.chip);
    const auto at=f.pad.Get<pixie::Transform2D>().position;
    const auto before=wire.Get<WireState>();
    CHECK(!hidden.Get<Inside>().shown && !wire.Get<pixie::Path>().visible);
    CHECK(!hidden.Has<PresentedInside>());
    const double compactHeight=f.chip.Get<Piece>().height;
    auto gear=Sandbox::GearOf(f.chip,rig.camera);
    CHECK(gear.has_value());
    if (!gear) return;
    rig.Click(rig.Screen(gear->at));
    CHECK(f.chip.Get<Chip>().revealed && !rig.Game().Viewing());
    CHECK(hidden.Get<Inside>().shown && wire.Get<pixie::Path>().visible);
    CHECK(hidden.Has<PresentedInside>());
    CHECK(f.chip.Get<Piece>().height>compactHeight);
    const auto saved = SavesFolder("LogicSandbox") / "bundles" / "revealed-board-fixture.json";
    CHECK(SaveChipDocument(rig.world,rig.types,f.chip,"revealed board",saved,false).ok);
    {
        Rig reloaded;
        const auto copies=PlaceTemplate(reloaded.world,reloaded.types,saved,{0,0});
        CHECK(copies.size()==1);
        if(!copies.empty()) {
            CHECK(!copies.front().Get<Chip>().revealed);
            CHECK(std::abs(copies.front().Get<Piece>().height-compactHeight)<1e-7);
            for(const auto e:ContentsOf(reloaded.world,copies.front()))
                if(e.Has<Piece>() && e.Get<Inside>().chip==copies.front().Id()) CHECK(e.Get<Inside>().shown==IsBoardControl(e));
        }
    }
    std::filesystem::remove(saved);
    CHECK(Near(at,f.pad.Get<pixie::Transform2D>().position));
    CHECK(wire.Get<WireState>().sent==before.sent && wire.Get<WireState>().arrived==before.arrived);
    gear=Sandbox::GearOf(f.chip,rig.camera);
    CHECK(gear.has_value());
    if (!gear) return;
    rig.Click(rig.Screen(gear->at));
    CHECK(!f.chip.Get<Chip>().revealed && !hidden.Get<Inside>().shown);
    CHECK(!wire.Get<pixie::Path>().visible && !hidden.Has<PresentedInside>());
    CHECK(Near(at,f.pad.Get<pixie::Transform2D>().position));
    int visited=0;
    EachPresented<const Piece>(rig.world,[&](pixie::Entity e,const Piece&) { ++visited;CHECK(e!=hidden); });
    CHECK(visited==7);
}

TEST(CircuitBoardCompactChipPinsStayOnTheirOwnBodies) {
    Rig rig;
    const auto piece=CreatePiece(rig.world,PieceKind::Chip,{20,30});
    auto& p=piece.Get<Piece>();p.inputs=64;p.outputs=64;p.width=240;p.height=180;
    for(int i=0;i<64;++i) { const double y=-0.9+1.8*(i+0.5)/64;p.inputPositions.push_back({-1,y});p.outputPositions.push_back({1,y}); }
    const auto g=GeometryOf(piece);
    CHECK(BoxHalfSize(p).y==90);
    CHECK(g->inputs.size()==64 && g->outputs.size()==64);
    for (const auto& pin:g->inputs) CHECK(std::abs(pin.base.y-30)<=90 && pin.base.x==-100);
    for (const auto& pin:g->outputs) CHECK(std::abs(pin.base.y-30)<=90 && pin.base.x==140);
}

TEST(PhysicalLevelRoutingIncludesDistantDockedPortsAndRotatedComponents) {
    Rig rig;
    std::vector<pixie::Entity> parts,wires;
    for(int i=0;i<8;++i) {
        const auto input=CreatePiece(rig.world,PieceKind::In,{-400.0,i*30.0});
        const auto output=CreatePiece(rig.world,PieceKind::Out,{700.0,i*30.0});
        const auto gate=CreatePiece(rig.world,PieceKind::Buf,{(i%4)*140.0,(i/4)*140.0});
        gate.Get<pixie::Transform2D>().rotation=std::numbers::pi/2;
        parts.insert(parts.end(),{input,output,gate});
        wires.push_back(CreateWire(rig.world,input,gate,0,{}));wires.push_back(CreateWire(rig.world,gate,output,0,{}));
    }
    parts.insert(parts.end(),wires.begin(),wires.end());
    const auto chip=MakeChip(rig.world,parts,"rotated route fixture",{0,0},false,true);
    auto& p=chip.Get<Piece>();p.width=320;p.height=160;p.inputPositions.clear();p.outputPositions.clear();
    for(int i=0;i<8;++i) {p.inputPositions.push_back({-1,-0.8+i*0.2});p.outputPositions.push_back({1,-0.8+i*0.2});}
    chip.Get<Chip>().contentScale=0.15;chip.Get<Chip>().contentCenter={210,70};chip.Get<Chip>().placed=false;
    RoutePhysicalLevel(rig.world,chip);
    for(const auto e:wires) {
        const auto& w=e.Get<Wire>();const auto& path=e.Get<pixie::Path>();
        CHECK(path.points.size()>=2);
        CHECK(Near(BoxPoint(e.Get<pixie::Transform2D>(),path.points.front()),GeometryOf(rig.world.Wrap(w.from))->outputs[w.fromPin].end));
        CHECK(Near(BoxPoint(e.Get<pixie::Transform2D>(),path.points.back()),GeometryOf(rig.world.Wrap(w.to))->inputs[w.toPin].end));
    }
}

TEST(CircuitBoardExpansionDetoursExternalWiresAndRestoresAuthoredRoutes) {
    Rig rig;
    const auto display = CreatePiece(rig.world, PieceKind::Display8, {0,0});
    display.Get<Piece>().inputs = 7;
    display.Get<Piece>().width = 120;
    display.Get<Piece>().height = 100;
    const auto decoder = CreatePiece(rig.world, PieceKind::Buf, {0,300});
    const auto port = CreatePiece(rig.world, PieceKind::In, {-200,300});
    const auto localWire = CreateWire(rig.world, port, decoder, 0, {});
    const auto board = MakeChip(rig.world, std::vector{display,decoder,port,localWire}, "display board", {0,0}, false, true);
    auto& c = board.Get<Chip>();
    c.board = c.device = true;
    c.contentScale = 1;
    c.contentCenter = {0,0};
    board.Get<Piece>().inputPositions = {{0,1}};
    RevealCircuitBoard(rig.world, board, false);
    const auto source = CreatePiece(rig.world, PieceKind::In, {-500,220});
    const auto target = CreatePiece(rig.world, PieceKind::Out, {500,220});
    const auto wire = CreateWire(rig.world, source, target, 0, {{-300,220},{300,220}});
    const auto input = CreatePiece(rig.world, PieceKind::In, {500,500});
    const auto attached = CreateWire(rig.world, input, board, 0, {});
    const auto neighbour = CreatePiece(rig.world, PieceKind::Buf, {0,430});
    neighbour.Get<Piece>().label = "clearance neighbour";
    const auto neighbourAt = neighbour.Get<pixie::Transform2D>().position;
    const auto points = wire.Get<pixie::Path>().points;
    const auto bends = wire.Get<Wire>().bends;
    auto& signal = wire.Get<WireState>();
    signal.sent = 1; signal.arrived = 0; signal.front = 0.25;
    signal.pending = {{1,0.25},{0,0.1}};
    const auto at = display.Get<pixie::Transform2D>().position;
    RevealCircuitBoard(rig.world, board, true);
    CHECK(wire.Has<BoardWireRoute>());
    CHECK(wire.Get<Wire>().bends == bends);
    CHECK(wire.Get<pixie::Path>().points != points);
    CHECK(Near(at, display.Get<pixie::Transform2D>().position));
    CHECK(neighbour.Has<BoardDisplacement>());
    CHECK(!Near(neighbourAt,neighbour.Get<pixie::Transform2D>().position));
    const auto box = GeometryOf(board)->body;
    const double left = box[0].x, top = box[0].y, right = box[2].x, bottom = box[2].y;
    const auto& detour = wire.Get<pixie::Path>().points;
    for (std::size_t i = 1; i < detour.size(); ++i) {
        const auto a = detour[i-1], b = detour[i];
        if (std::abs(a.y-b.y) < 1e-7)
            CHECK(!(a.y>top && a.y<bottom && std::max(a.x,b.x)>left && std::min(a.x,b.x)<right));
        else
            CHECK(!(a.x>left && a.x<right && std::max(a.y,b.y)>top && std::min(a.y,b.y)<bottom));
    }
    CHECK(Near(attached.Get<pixie::Path>().points.back(), GeometryOf(board)->inputs[0].end));
    RouteAgain(rig.world, wire);
    CHECK(wire.Has<BoardWireRoute>());
    CHECK(signal.sent == 1 && signal.arrived == 0 && signal.front == 0.25);
    CHECK(signal.pending.size() == 2 && signal.pending[0].at == 0.25 && signal.pending[1].value == 0);
    const auto saves = SavesFolder("LogicSandbox") / "expansion-layout-fixture";
    CHECK(SaveToLibrary(rig.world,rig.types,{},"expansion layout",saves).ok);
    bool checkedSave = false;
    for (const auto& saved : ListSaves(saves)) if (saved.name == "expansion layout" && saved.whole && saved.bundle) {
        checkedSave = true;
        Rig loaded;
        std::vector<pixie::Entity> added;
        CHECK(LoadFromLibrary(loaded.world,loaded.types,saved,{0,0},added).ok);
        bool found = false;
        loaded.world.Each<const Piece>([&](pixie::Entity e,const Piece& p) {
            if (p.label != "clearance neighbour") return;
            found = true;
            CHECK(Near(e.Get<pixie::Transform2D>().position,neighbourAt));
            CHECK(!e.Has<BoardDisplacement>());
        });
        CHECK(found);
    }
    CHECK(checkedSave);
    RevealCircuitBoard(rig.world, board, false);
    CHECK(!neighbour.Has<BoardDisplacement>());
    CHECK(Near(neighbourAt,neighbour.Get<pixie::Transform2D>().position));
    CHECK(!wire.Has<BoardWireRoute>());
    CHECK(wire.Get<Wire>().bends == bends && wire.Get<pixie::Path>().points == points);
    CHECK(Near(attached.Get<pixie::Path>().points.back(), GeometryOf(board)->inputs[0].end));
    std::filesystem::remove_all(saves);
}
