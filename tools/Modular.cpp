#include "CalculatorDemo.hpp"
#include "CircuitBoard.hpp"
#include "Telemetry.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <tuple>
#include <numbers>
#include <stdexcept>
#include <cstdlib>

namespace {
using E=pixie::Entity;
using Json=nlohmann::json;
using Source=std::pair<entt::entity,int>;
void Need(bool ok,std::string_view why) {if(!ok) throw std::runtime_error(std::string(why));}
struct Group {
    std::vector<E> items,inputs,outputs;
    std::map<Source,E> in,out;
    E chip,display,decoder;
};
void Pose(E e,pxPoint at,double scale=1.0,double rotation=0.0) {
    auto& t=e.Get<pixie::Transform2D>();t.position=at;t.scale={scale,scale};t.rotation=rotation;
}
void Compact(E e,double w,double h) {
    auto& p=e.Get<Piece>();p.width=w;p.height=h;p.inputPositions.clear();p.outputPositions.clear();
    for(int i=0;i<InputPins(p);++i) p.inputPositions.push_back({-1,-0.9+1.8*(i+0.5)/InputPins(p)});
    for(int i=0;i<OutputPins(p);++i) p.outputPositions.push_back({1,-0.9+1.8*(i+0.5)/OutputPins(p)});
}
pxRect Extent(const std::vector<E>& items,bool skipPorts) {
    double l=1e30,t=1e30,r=-1e30,b=-1e30;
    for(const auto e:items) if(e.Has<Piece>()) {
        const auto k=e.Get<Piece>().kind;
        if(skipPorts && (k==PieceKind::In||k==PieceKind::Out)) continue;
        const auto g=GeometryOf(e.Get<Piece>(),e.Has<Inside>()?LocalTransform(e.Get<Inside>()):e.Get<pixie::Transform2D>());
        for(const auto p:g.body) {l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);}
    }
    return {l,t,r-l,b-t};
}
E Port(Rig& rig,Group& g,bool output,Source source,std::string label) {
    auto& map=output?g.out:g.in; if(map.contains(source)) return map.at(source);
    auto& list=output?g.outputs:g.inputs;
    auto e=CreatePiece(rig.world,output?PieceKind::Out:PieceKind::In,{0,static_cast<double>(list.size())});
    e.Get<Piece>().label=std::move(label);e.Get<Piece>().portOrder=static_cast<int>(list.size());
    Pose(e,{0,static_cast<double>(list.size())},0.18);
    list.push_back(e);g.items.push_back(e);map.emplace(source,e);return e;
}
E Link(Rig& rig,E from,int fp,E to,int tp) {return CreateWire(rig.world,from,to,tp,{},fp);}
void Body(Rig& rig,Group& g,std::string name,pxPoint at,double w,double h) {
    const auto extent=Extent(g.items,true);
    g.chip=MakeChip(rig.world,g.items,std::move(name),at,false,true);
    auto& c=g.chip.Get<Chip>();c.device=false;c.contentCenter={extent.x+extent.width/2,extent.y+extent.height/2};
    c.contentScale=std::min((w-64)/(extent.width+64),(h-64)/(extent.height+64));
    Compact(g.chip,w,h);c.placed=false;
}
Source Trace(Rig& rig,E target,int pin,const std::set<entt::entity>& added) {
    for(int depth=0;depth<24;++depth) {
        E wire;
        rig.world.Each<const Wire>([&](E e,const Wire& w){if(w.to==target.Id() && w.toPin==pin) wire=e;});
        Need(bool(wire),"missing input in boundary audit");
        const auto& w=wire.Get<Wire>();const auto from=rig.world.Wrap(w.from);pin=w.fromPin;
        if(!added.contains(from.Id())) return {from.Id(),pin};
        if(from.Has<Chip>()) { target=PortsOf(rig.world,from).outputs.at(pin);pin=0; }
        else if(from.Get<Piece>().kind==PieceKind::In) {
            pin=from.Get<Inside>().port;target=rig.world.Wrap(from.Get<Inside>().chip);
        } else {target=from;pin=0;}
    }
    throw std::runtime_error("cyclic boundary adapter");
}
void Build(Rig& rig,E root,Json& report) {
    std::vector<E> direct,pieces,wires;
    for(const auto e:ContentsOf(rig.world,root)) if(e.Get<Inside>().chip==root.Id()) direct.push_back(e);
    std::map<entt::entity,int> membership;
    std::array<Group,5> groups;
    std::array<std::string,4> names={"entry","A","B","="};
    std::vector<E> controls;
    for(const auto e:direct) if(e.Has<Piece>()) {
        pieces.push_back(e); const auto& p=e.Get<Piece>();int group=0;
        if(p.kind==PieceKind::Display8) {
            const auto it=std::find(names.begin(),names.end(),p.label);Need(it!=names.end(),"unknown display");
            group=static_cast<int>(it-names.begin())+1;groups[group].display=e;
        } else if(p.kind==PieceKind::Pinpad || p.kind==PieceKind::Button || (p.kind==PieceKind::Power && p.label=="SUB")) {group=-1;controls.push_back(e);}
        membership[e.Id()]=group;
    } else if(e.Has<Wire>()) wires.push_back(e);
    for(const auto wire:wires) {
        const auto& w=wire.Get<Wire>();const int to=membership.at(w.to);
        if(to>0 && rig.world.Wrap(w.from).Has<Chip>()) {
            const auto from=rig.world.Wrap(w.from);
            if(from.Get<Chip>().name.starts_with("bcd ")) {membership[w.from]=to;groups[to].decoder=from;}
        }
    }
    for(int i=1;i<5;++i) Need(groups[i].display && groups[i].decoder,"missing attached BCD/display pair");
    Need(controls.size()==4,"expected Pinpad, AC, SUB and compute outside the core");
    std::vector<std::tuple<entt::entity,int,entt::entity,int>> original;
    for(const auto wire:wires) {const auto& w=wire.Get<Wire>();original.push_back({w.from,w.fromPin,w.to,w.toPin});}
    ExplodeChip(rig.world,root);
    for(const auto e:pieces) if(membership.at(e.Id())>=0) groups[membership.at(e.Id())].items.push_back(e);
    struct External {int fromGroup;E from;int fromPin;int toGroup;E input;};
    std::vector<External> external;
    std::set<std::tuple<entt::entity,int,int>> boundaries;
    std::set<entt::entity> adapters;
    for(const auto e:wires) {
        auto& w=e.Get<Wire>();const int a=membership.at(w.from),b=membership.at(w.to);
        Need(b>=0,"controls unexpectedly consume a circuit output");
        w.bends.clear();
        if(a==b) {groups[b].items.push_back(e);continue;}
        const Source source{w.from,w.fromPin};
        const auto from=rig.world.Wrap(w.from);
        E out=from;
        if(a>=0) {
            const bool known=groups[a].out.contains(source);
            out=Port(rig,groups[a],true,source,std::format("{}{}",b>0?names[b-1]:"signal",w.fromPin));adapters.insert(out.Id());
            if(!known) groups[a].items.push_back(Link(rig,from,w.fromPin,out,0));
        }
        const auto input=Port(rig,groups[b],false,source,a<0 ? (from.Get<Piece>().kind==PieceKind::Pinpad?std::format("key{}",w.fromPin):from.Get<Piece>().label) : std::format("b{}",w.toPin));
        adapters.insert(input.Id());
        if(boundaries.insert({source.first,source.second,b}).second) external.push_back({a,out,a<0?w.fromPin:0,b,input});
        w.from=input.Id();w.fromPin=0;groups[b].items.push_back(e);
    }
    // Dense folded pipeline, with the return row reversed. Bus adapters rotate into short horizontal rows.
    std::vector<E> modules,small;
    for(const auto e:groups[0].items) if(e.Has<Piece>() && !adapters.contains(e.Id())) {
        if(e.Has<Chip>()) modules.push_back(e);else small.push_back(e);
    }
    std::sort(modules.begin(),modules.end(),[](E a,E b){return a.Get<Chip>().name<b.Get<Chip>().name;});
    for(std::size_t i=0;i<modules.size();++i) {
        const int row=static_cast<int>(i/4),col=static_cast<int>(i%4);
        Compact(modules[i],240,180);
        Pose(modules[i],{(row%2?3-col:col)*370.0,row*400.0},0.8,row%2?std::numbers::pi:0.0);
    }
    int auxiliary=0; std::map<char,int> indicators;
    for(std::size_t i=0;i<small.size();++i) {
        const auto e=small[i];const auto k=e.Get<Piece>().kind;
        if(k==PieceKind::Relay) {
            const auto label=e.Get<Piece>().label;const char bank=label.empty()?'N':label.front();
            const int row=bank=='A'?0:bank=='B'?1:bank=='S'?2:3;
            Pose(e,{indicators[bank]++*14.0,1450.0+row*30},0.18);continue;
        }
        const int col=auxiliary%6,row=auxiliary/6;++auxiliary;
        const bool bus=k==PieceKind::Pack||k==PieceKind::Unpack;
        if(bus) Compact(e,20,180);
        const double scale=bus?0.45:(k==PieceKind::Relay||k==PieceKind::Splitter?0.3:kPieceSize/kSpritePixels);
        Pose(e,{col*200.0,1000.0+row*100},scale,bus?-std::numbers::pi/2:0.0);
    }
    Body(rig,groups[0],"calculator core",{-430,0},340,460);adapters.insert(groups[0].chip.Id());
    // Put display headers on the side nearest each display row; inputs from controls stay on the left.
    auto& core=groups[0].chip.Get<Piece>();
    for(std::size_t i=0;i<groups[0].outputs.size();++i) {
        const auto label=groups[0].outputs[i].Get<Piece>().label;
        const double f=(i+0.5)/groups[0].outputs.size();
        core.outputPositions[i]={1,-0.94+1.88*f};
        if(label.starts_with("A")) core.outputPositions[i]={-0.85+1.7*f,-1};
        if(label.starts_with("=")) core.outputPositions[i]={-0.85+1.7*f,1};
    }
    for(int i=1;i<5;++i) {
        auto& g=groups[i];const auto display=g.display,decoder=g.decoder;
        Pose(display,{0,0},1);Compact(decoder,240,180);Pose(decoder,{0,320},0.8,-std::numbers::pi/2);
        const double x=i==1||i==3?260:1120,y=i<=2?-190.0:190.0;
        g.chip=MakeChip(rig.world,g.items,"display "+names[i-1]+" with BCD",{x,y},false,true);
        adapters.insert(g.chip.Id());
        auto& c=g.chip.Get<Chip>();c.board=true;c.device=true;c.contentScale=0.6;c.contentCenter={0,0};c.placed=false;
        const double width=2*BoxHalfSize(display.Get<Piece>()).x+160;
        Compact(g.chip,width*0.6,(2*BoxHalfSize(display.Get<Piece>()).y+160)*0.6);
        for(std::size_t j=0;j<g.inputs.size();++j) g.chip.Get<Piece>().inputPositions[j]={-0.94+1.88*(j+0.5)/g.inputs.size(),1};
    }
    for(const auto e:controls) {
        const auto k=e.Get<Piece>().kind;
        if(k==PieceKind::Pinpad) Pose(e,{-1070,0},1.2);
        else {const auto& label=e.Get<Piece>().label;const double y=label=="AC"?-150.0:label=="SUB"?0.0:150.0;Pose(e,{-820,y},k==PieceKind::Power?1.8*kPieceSize/kSpritePixels:1.8);}
    }
    for(auto& g:groups) {
        for(const auto& list:{g.inputs,g.outputs}) for(const auto e:list) {
            const auto dock=ChipLocalTransform(e);auto& in=e.Get<Inside>();in.position=dock.position;in.rotation=dock.rotation;in.scale=dock.scale;
        }
        g.chip.Get<Chip>().placed=false;
    }
    for(const auto& link:external) {
        E from=link.from;int pin=link.fromPin;
        if(link.fromGroup>=0) {pin=from.Get<Inside>().port;from=groups[link.fromGroup].chip;}
        Link(rig,from,pin,groups[link.toGroup].chip,link.input.Get<Inside>().port);
    }
    MarkWiresChanged(rig.world);PlaceContents(rig.world,nullptr);
    for(std::size_t i=0;i<original.size();++i) {
        const auto [from,fp,to,tp]=original[i];
        Need(Trace(rig,rig.world.Wrap(to),tp,adapters)==Source{from,fp},"logical boundary audit failed");
    }
    std::cerr<<"Boundary trace passed; routing physical levels\n";
    report["original_edges_traced"]=original.size();report["core_inputs"]=core.inputs;report["core_outputs"]=core.outputs;
    report["controls_outside_core"]=controls.size();report["attached_bcd_displays"]=4;
    for(auto& g:groups) RoutePhysicalLevel(rig.world,g.chip);
    std::vector<E> top;
    rig.world.Each<const Piece>([&](E e,const Piece&){if(!e.Has<Inside>()) top.push_back(e);});
    rig.world.Each<const Wire>([&](E e,const Wire&){if(!e.Has<Inside>()) top.push_back(e);});
    const auto wrapper=MakeChip(rig.world,top,"modular calculator",{0,0},false,true);
    auto& c=wrapper.Get<Chip>();c.device=false;c.board=false;c.contentScale=1;c.contentCenter={0,0};c.placed=false;
    PlaceContents(rig.world,nullptr);RoutePhysicalLevel(rig.world,wrapper);
    report["wrapper_id"]=entt::to_integral(wrapper.Id());
}
}

void PolishDisplays(Rig& rig, E root, Json& report) {
    std::vector<E> modules;
    for (const auto e : ContentsOf(rig.world, root))
        if (e.Has<Chip>() && e.Get<Inside>().chip == root.Id() && e.Get<Chip>().board) modules.push_back(e);
    Need(modules.size() == 4, "expected four modular display boards");
    for (const auto module : modules) {
        E display, decoder;
        for (const auto e : ContentsOf(rig.world, module)) {
            if (!e.Has<Piece>() || e.Get<Inside>().chip != module.Id()) continue;
            if (e.Get<Piece>().kind == PieceKind::Display8) display = e;
            if (e.Has<Chip>()) decoder = e;
        }
        Need(display && decoder, "missing display or decoder");
        const bool leftColumn = module.Get<Inside>().position.x < 700;
        auto& in = decoder.Get<Inside>();
        const double side = leftColumn ? 1.0 : -1.0;
        in.position = {side * (BoxHalfSize(display.Get<Piece>()).x + 100.0), 0};
        in.rotation = leftColumn ? std::numbers::pi : 0.0;
        in.scale = {0.6, 0.6};
        // Side-facing outputs head toward the display rather than looping through the decoder.
        Compact(decoder, 240, 180);
        module.Get<Chip>().placed = false;
        RoutePhysicalLevel(rig.world, module);
    }
    root.Get<Chip>().placed = false;
    PlaceContents(rig.world, nullptr);
    report["display_modules_repositioned"] = modules.size();
    report["layout"] = "inner sides, facing the displays";
}

int main(int argc,char** argv) {
    const bool polish = argc == 4 && std::string_view(argv[1]) == "--polish";
    if(argc!=3 && !polish) return 2;
    const char* source = argv[polish ? 2 : 1];
    const auto output=std::filesystem::absolute(argv[polish ? 3 : 2]);Json report;
    const std::string saveName = polish ? "codex: modular calculator polished" : "modular calculator";
    try {
        Need(!std::filesystem::exists(output),"choose a new save path");std::filesystem::create_directories(output.parent_path());
        const auto data=(output.parent_path()/"user-data").string();
#ifdef _WIN32
        _putenv_s("PIXIE_USER_DATA",data.c_str());
#else
        setenv("PIXIE_USER_DATA",data.c_str(),1);
#endif
        {
            Rig rig;
            E wrapper;
            if (polish) {
                Json sourceDoc; std::ifstream input(source); input >> sourceDoc;
                SaveInfo save{source, sourceDoc.at("root").get<std::string>(), "bundles", true, true};
                std::vector<E> contents;
                Need(LoadFromLibrary(rig.world, rig.types, save, {0, 0}, contents).ok && !contents.empty(), "source calculator load failed");
                wrapper = MakeChip(rig.world, contents, saveName, {0, 0}, false, true);
                wrapper.Get<Chip>().contentScale = 1.0;
                wrapper.Get<Chip>().contentCenter = {0, 0};
            } else {
                const auto loaded=PlaceTemplate(rig.world,rig.types,source,{0,0});Need(loaded.size()==1,"source calculator load failed");
                wrapper = loaded.front();
            }
            if (polish) PolishDisplays(rig, wrapper, report);
            else { Build(rig, wrapper, report); wrapper=rig.world.Wrap(static_cast<entt::entity>(report["wrapper_id"].get<std::uint32_t>())); }
            Need(SaveChipDocument(rig.world,rig.types,wrapper,saveName,output,false).ok,"save failed");
            Json doc;std::ifstream in(output);in>>doc;in.close();
            for(auto* meta:{&doc["meta"],&doc["circuits"][doc["root"].get<std::string>()]["meta"]}) {(*meta)["whole"]=true;(*meta)["chipDocument"]=false;(*meta)["device"]=false;(*meta)["board"]=false;}
            std::ofstream out(output);out<<doc.dump()<<'\n';
        }
        Rig rig(false,false,true);rig.Game().GetPanel().SetNumberToolsVisible(false);
        SaveInfo save{output,saveName,"bundles",true,true};std::vector<E> added;
        Need(LoadFromLibrary(rig.world,rig.types,save,{0,0},added).ok,"fresh modular load failed");rig.world.Each<const Piece>([](E e,const Piece&){UpdateLook(e,false);});RouteAllWires(rig.world,false);PlaceContents(rig.world,nullptr);rig.Run(1);
        calculator::Calculator calc;
        rig.world.Each<const Piece>([&](E e,const Piece& p){
            if(p.kind==PieceKind::Pinpad) calc.pinpad=e;
            if(p.kind==PieceKind::Button && p.label=="AC") calc.ac=e;
            if(p.kind==PieceKind::Button && p.label=="compute") calc.compute=e;
            if(p.kind==PieceKind::Power && p.label=="SUB") calc.sub=e;
            if(p.kind==PieceKind::Display8 && p.label=="A") calc.displayA=e;
            if(p.kind==PieceKind::Display8 && p.label=="B") calc.displayB=e;
            if(p.kind==PieceKind::Display8 && p.label=="=") calc.result=e;
        });
        Need(calc.pinpad && calc.ac && calc.sub && calc.compute && calc.result,"missing controls");FrameCircuitOverview(rig.world,rig.camera);
        const auto click=[&](E e,int key=-1) {const auto at=key<0?e.Get<pixie::Transform2D>().position:BoxPoint(e.Get<pixie::Transform2D>(),PinpadKey(key).center);rig.Click(rig.Screen(at));};
        click(calc.ac);Need(calculator::Settle(rig,calc.pinpad),"clear failed");
        for(int key:{1,2,3,kPinpadOk,4,5,6,7,8,9,kPinpadOk}) click(calc.pinpad,key);
        Need(calculator::Settle(rig,calc.pinpad),"entry failed");
        Need(calculator::Shown(rig,calc.displayA)==123 && calculator::Shown(rig,calc.displayB)==456789,"wrong operands");
        report["cases"]=Json::array();
        for(bool sub:{false,true}) {
            if(calc.sub.Get<Piece>().on!=sub) click(calc.sub);
            click(calc.compute);Need(calculator::Settle(rig,calc.pinpad),"compute did not settle");
            const auto value=calculator::ShownSigned(rig,calc.result),expected=sub?-456666ll:456912ll;
            report["cases"].push_back({{"actual",value},{"expected",expected}});Need(value==expected,"wrong result");
        }
        SampleTelemetry(rig.world);const auto& t=TelemetryOf(rig.world);report["pieces"]=t.pieces;report["wires"]=t.wires;report["chips"]=t.chips;
        report["status"]="passed";
    } catch(const std::exception& e) {report["status"]="failed";report["error"]=e.what();}
    std::ofstream receipt(output.string()+".report.json");receipt<<report.dump(2);std::cout<<report.dump(2)<<'\n';return report["status"]=="passed"?0:1;
}
