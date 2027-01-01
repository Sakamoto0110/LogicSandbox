#include "CalculatorDemo.hpp"
#include "CircuitBoard.hpp"
#include "Telemetry.hpp"
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;
void Require(bool ok, std::string_view why) { if (!ok) throw std::runtime_error(std::string(why)); }
std::vector<std::string> ElectricalGraph(Rig& rig) {
    std::vector<std::string> records;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        const auto* inside = e.TryGet<Inside>();
        records.push_back(std::format("p:{}:{}:{}:{}:{}:{:.17g}:{}:{}:{}:{}", entt::to_integral(e.Id()), static_cast<int>(p.kind), p.inputs, p.outputs,
            p.on, p.period, p.value, inside ? entt::to_integral(inside->chip) : 0, inside ? inside->port : -1, e.Has<Chip>() && e.Get<Chip>().device));
    });
    rig.world.Each<const Wire>([&](pixie::Entity e, const Wire& w) {
        records.push_back(std::format("w:{}:{}:{}:{}:{}", entt::to_integral(e.Id()), entt::to_integral(w.from), w.fromPin, entt::to_integral(w.to), w.toPin));
    });
    std::sort(records.begin(), records.end()); return records;
}
Json GeometryReport(Rig& rig, pixie::Entity root) {
    std::vector<pixie::Entity> pieces,wires;
    for(const auto e:ContentsOf(rig.world,root)) {
        if(e.Get<Inside>().chip!=root.Id()) continue;
        if(e.Has<Piece>()) pieces.push_back(e); else if(e.Has<Wire>()) wires.push_back(e);
    }
    double left=1e30,top=1e30,right=-1e30,bottom=-1e30;
    std::size_t crossings=0;
    for(const auto e:pieces) {
        const auto p=GeometryOf(e.Get<Piece>(),LocalTransform(e.Get<Inside>()));
        for(const auto at:p.body) {left=std::min(left,at.x);top=std::min(top,at.y);right=std::max(right,at.x);bottom=std::max(bottom,at.y);}
    }
    for(const auto wire:wires) {
        const auto& w=wire.Get<Wire>();const auto& route=wire.Get<pixie::Path>().points;
        for(const auto e:pieces) {
            if(e.Id()==w.from||e.Id()==w.to||e.Get<Piece>().kind!=PieceKind::Chip) continue;
            const auto g=GeometryOf(e.Get<Piece>(),LocalTransform(e.Get<Inside>()));
            double l=1e30,t=1e30,r=-1e30,b=-1e30;
            for(const auto p:g.body) {l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);}
            for(std::size_t i=1;i<route.size();++i) {
                const auto a=route[i-1],z=route[i];
                const bool horizontal=std::abs(a.y-z.y)<1e-6;
                const bool hit=horizontal ? a.y>t+1e-5 && a.y<b-1e-5 && std::max(a.x,z.x)>l+1e-5 && std::min(a.x,z.x)<r-1e-5
                    : a.x>l+1e-5 && a.x<r-1e-5 && std::max(a.y,z.y)>t+1e-5 && std::min(a.y,z.y)<b-1e-5;
                if(hit) {++crossings;break;}
            }
        }
    }
    return {{"width",right-left},{"height",bottom-top},{"area",(right-left)*(bottom-top)},{"wire_chip_crossings",crossings}};
}
void Click(Rig& rig, pixie::Entity e, Json& trace, int key = -1) {
    const auto at = key >= 0 ? BoxPoint(e.Get<pixie::Transform2D>(), PinpadKey(key).center) : e.Get<pixie::Transform2D>().position;
    const auto screen = rig.Screen(at);
    rig.Click(screen);
    trace.push_back({{"piece", entt::to_integral(e.Id())}, {"key", key}, {"screen", {screen.x, screen.y}}, {"world", {at.x, at.y}}});
}
}

int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "Usage: logic-board <source-calculator-package> <new-board-package>\n"; return 2; }
    const auto output = std::filesystem::absolute(argv[2]);
    Json report = {{"status", "running"}};
    try {
        Require(!std::filesystem::exists(output), "preserve the existing output and choose a new path");
        std::filesystem::create_directories(output.parent_path());
        const auto userData = (output.parent_path() / "user-data").string();
#ifdef _WIN32
        _putenv_s("PIXIE_USER_DATA", userData.c_str());
#else
        setenv("PIXIE_USER_DATA", userData.c_str(), 1);
#endif
        {
            Rig author;
            author.Game().GetPanel().SetNumberToolsVisible(false);
            const auto loaded = PlaceTemplate(author.world, author.types, argv[1], {0, 0});
            Require(loaded.size() == 1, "source calculator could not be loaded");
            report["geometry_before"] = GeometryReport(author,loaded.front());
            const auto before = ElectricalGraph(author);
            Require(LayoutCalculatorBoard(author.world, loaded.front()), "source is not a supported calculator circuit");
            Require(ElectricalGraph(author) == before, "layout changed the electrical graph");
            report["electrical_graph_unchanged"] = true;
            report["geometry_after"] = GeometryReport(author,loaded.front());
            Require(report["geometry_after"]["wire_chip_crossings"] == 0,"wires cross unrelated chip bodies");
            Require(SaveChipDocument(author.world, author.types, loaded.front(), loaded.front().Get<Chip>().name, output, false).ok, "board package could not be saved");
        }
        Rig rig(false, false, true);
        rig.Game().GetPanel().SetNumberToolsVisible(false);
        const auto loaded = PlaceTemplate(rig.world, rig.types, output, {0, 0});
        Require(loaded.size() == 1 && loaded.front().Get<Chip>().board, "board presentation did not survive reload");
        const auto root = loaded.front();
        calculator::Calculator calc;
        for (const auto e : ContentsOf(rig.world, root)) {
            if (e.Get<Inside>().chip != root.Id() || !e.Has<Piece>()) continue;
            const auto& p = e.Get<Piece>();
            Require(!e.Get<Inside>().onFace && e.Get<Inside>().shown == IsBoardControl(e), "collapsed board visibility mismatch");
            if (p.kind == PieceKind::Pinpad) calc.pinpad = e;
            if (p.kind == PieceKind::Button && p.label == "AC") calc.ac = e;
            if (p.kind == PieceKind::Button && p.label == "compute") calc.compute = e;
            if (p.label == "SUB") calc.sub = e;
            if (p.label == "A") calc.displayA = e;
            if (p.label == "B") calc.displayB = e;
            if (p.label == "=") calc.result = e;
        }
        Require(calc.pinpad && calc.ac && calc.compute && calc.sub && calc.displayA && calc.displayB && calc.result, "physical controls missing");
        rig.Run(1);
        Require(FrameCircuitBoard(rig.world, rig.camera, root), "cannot frame physical controls");
        Json clicks = Json::array();
        Click(rig, calc.ac, clicks);
        Require(calculator::Settle(rig, calc.pinpad), "physical clear did not settle");
        for (const int key : {1, 2, 3, kPinpadOk, 4, 5, 6, 7, 8, 9, kPinpadOk}) Click(rig, calc.pinpad, clicks, key);
        Require(calculator::Settle(rig, calc.pinpad), "physical key entry did not settle");
        report["a"] = calculator::Shown(rig, calc.displayA); report["b"] = calculator::Shown(rig, calc.displayB);
        Require(report["a"] == 123 && report["b"] == 456789, "physical operand entry mismatch");
        report["cases"] = Json::array();
        if (calc.sub.Get<Piece>().on) Click(rig, calc.sub, clicks);
        for (const bool subtract : {false, true}) {
            if (subtract) Click(rig, calc.sub, clicks);
            Click(rig, calc.compute, clicks);
            Require(calculator::Settle(rig, calc.pinpad), "physical calculation did not settle");
            const auto actual = calculator::ShownSigned(rig, calc.result), expected = subtract ? -456666ll : 456912ll;
            report["cases"].push_back({{"operation", subtract ? "subtract" : "add"}, {"expected", expected}, {"actual", actual}});
            Require(actual == expected, "physical calculation result mismatch");
        }
        const auto padAt = calc.pinpad.Get<pixie::Transform2D>().position;
        RevealCircuitBoard(rig.world, root, true);
        const auto afterAt=calc.pinpad.Get<pixie::Transform2D>().position;
        const double displacement=std::hypot(afterAt.x-padAt.x,afterAt.y-padAt.y);
        report["reveal_control_displacement"] = displacement;
        Require(displacement < 1e-7, "reveal moved physical controls");
        for (const auto e : ContentsOf(rig.world, root))
            if (e.Get<Inside>().chip == root.Id()) Require(e.Get<Inside>().shown, "reveal left direct components hidden");
        Require(calculator::ShownSigned(rig,calc.result) == -456666, "reveal changed the result");
        report["reveal_preserves_controls_and_result"] = true;
        RevealCircuitBoard(rig.world, root, false);
        report["mouse_clicks"] = clicks;
        report["numeric_forwarding_visible"] = rig.Game().GetPanel().NumberToolsVisible();
        report["board_reloaded"] = true;
        SampleTelemetry(rig.world);
        const auto& t = TelemetryOf(rig.world);
        report["pieces"] = t.pieces; report["wires"] = t.wires; report["chips"] = t.chips;
        report["status"] = "passed";
    } catch (const std::exception& error) { report["status"] = "failed"; report["error"] = error.what(); }
    std::ofstream file(output.string() + ".report.json"); file << report.dump(2) << '\n';
    std::cout << report.dump(2) << '\n';
    return report["status"] == "passed" ? 0 : 1;
}
