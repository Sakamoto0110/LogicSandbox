#include "CatalogBench.hpp"
#include "Cpu8Rom.hpp"
#include "logic_circuit/Circuit.hpp"
#include <nlohmann/json.hpp>
#include "LessonPanel.hpp"

#include <array>
#include <filesystem>
#include <format>
#include <fstream>

namespace {
using K = PieceKind;
using Key = pixie::Key;

// Drive the external instruction and control pins. The board uses a combinational ROM here.
struct Core : catalog_test::Bench {
    Core() : Bench("pipeline cpu 8") {
        Set("IE", true);
        Pulse("CLR");
    }
    void Feed(int word, int control = 0) {
        Word("I", word, 12);
        Word("U", control, 12);
        Settle();
        Pulse("CLK");
    }
    void Check(int pc, int a, int out = 0) {
        const int realPc = Value("PC", 8), realA = Value("A", 8), realOut = Value("OUT", 8);
        if (pc != realPc || a != realA || out != realOut)
            std::fprintf(stderr, "Expected PC/A/OUT %d/%d/%d. Read %d/%d/%d.\n", pc, a, out, realPc, realA, realOut);
        CHECK(pc == realPc && a == realA && out == realOut);
    }
};
}

TEST(Cpu8AssemblerSeparatesProgramAndCustomControlWords) {
    const auto demo = cpu8::Assemble(cpu8::InterruptProgram);
    CHECK(demo && demo.code[0] == 0x1c8 && demo.code[1] == 0x22a);
    CHECK(demo.code[4] == 1 && demo.controls[1] == 0xa01);
    CHECK(cpu8::Bits(demo.code[0]) == "0001 11001000");
    CHECK(cpu8::Disassemble(demo.code[4], demo) == "TICK");
    for (int i = 252; i < 256; ++i) CHECK(demo.code[i] == 0x820);
    CHECK(demo.code[32] == 0x163 && demo.code[35] == 0xe00 && demo.code[36] == cpu8::Halt);
    const auto custom = cpu8::Assemble(cpu8::CustomProgram);
    CHECK(custom && custom.controls[2] == 0xe80 && custom.controls[3] == 0xf00);
    CHECK(custom.code[0] == 0x101 && custom.code[1] == 2 && custom.code[2] == 3);
    const auto forward = cpu8::Assemble("jmp exit\nloop: ldi 0b11111111 ; 255\nSUBI 0xff\nJNZ Loop\nexit: flip\n.op flip 15 XOR 255");
    CHECK(forward && forward.code[0] == 0x804 && forward.code[1] == 0x1ff && forward.code[2] == 0x3ff);
    CHECK(forward.code[3] == 0xa01 && forward.code[4] == 15 && forward.controls[15] == 0x5ff);
    for (int word = 0; word < 4096; ++word) {
        const auto raw = cpu8::Assemble(std::format(".word 0x{:03X}", word));
        CHECK(raw && raw.code[0] == word);
    }
}

TEST(Cpu8AssemblerRejectsOverlapsAndBadOperands) {
    for (const auto text : {"LDI 256", "LD 16", "ADD", "JZ typo", "NOP 0", "INC", "OUT 0", "ST -1",
        "HI:\nhi: HALT", ".op LDI 1 ADD 1", ".op INC 0 ADD 1", ".op INC 16 ADD 1",
        ".op INC 1 ADD 1\n.op SUB 1 ADD 2", ".op INC 1 ADD 1\n.op INC 2 SET 2", ".op HI 2 TEST 3 OUT",
        ".op HI 2 XOR 256", ".op HI 2 ROL 1", ".op HI 2 SET 0\nHI 1", ".vector 4 0", ".vector 2 bad",
        "NOP\n.org 0\nHALT", ".vector 0 4\n.org 252\nNOP", ".word 0x1000", ".org 255\nNOP\nHALT"}) {
        const auto image = cpu8::Assemble(text);
        if (image) std::fprintf(stderr, "Bad assembly accepted: %s\n", text);
        CHECK(!image && image.errorLine >= 0);
    }
}

TEST(Cpu8CoreForwardsALUAndStallsOnLoadUse) {
    Core c;
    c.Check(0, 0);
    c.Feed(0x1c8); c.Check(1, 0);
    CHECK(c.Read("IV") && !c.Read("EV"));
    c.Feed(0x22a); c.Check(2, 0);
    CHECK(c.Read("IV") && c.Read("EV"));
    c.Feed(0x70f); c.Check(3, 200);
    c.Feed(0x60f); c.Check(4, 242);
    c.Feed(0x001, 0xa01); c.Check(5, 242);
    CHECK(c.Read("HAZ"));
    c.Set("WAIT", true);
    c.Feed(0xf00); c.Check(5, 242);
    CHECK(c.Read("HAZ") && c.Read("EV"));
    c.Set("WAIT", false);
    c.Feed(0xf00); c.Check(5, 242);
    CHECK(c.Read("IV") && !c.Read("EV") && !c.Read("HAZ"));
    c.Feed(0xf00); c.Check(6, 242);
    c.Feed(0xf00); c.Check(7, 243, 243);
    CHECK(c.Read("HALT"));
    c.Feed(0x100); c.Check(7, 243, 243);
}

TEST(Cpu8CoreInterruptRetriesOldestInstructionAndRestoresA) {
    Core c;
    c.Feed(0x1c8);
    c.Feed(0x22a);
    c.Set("IRQ0", true);
    c.Feed(0x70f); c.Check(3, 200);
    CHECK(c.Read("PEND") && c.Read("FLUSH"));
    c.Set("IRQ0", false);
    c.Feed(0x202); c.Check(252, 200);
    CHECK(c.Read("ISR") && !c.Read("PEND") && !c.Read("IV") && !c.Read("EV"));
    c.Feed(0x820); c.Feed(0xf00); c.Feed(0x2ff); c.Check(32, 200);
    c.Feed(0x163); c.Feed(0xd00); c.Feed(0xe00); c.Check(35, 99);
    c.Feed(0x1ff); c.Check(36, 99, 99);
    c.Feed(0x1ff); c.Check(1, 200, 99);
    CHECK(!c.Read("ISR") && !c.Read("EV"));
    c.Feed(0x22a); c.Feed(0xf00); c.Feed(0x000); c.Check(4, 242, 99);
    CHECK(c.Read("HALT"));
}

namespace {
pxPoint Middle(pxRect r) { return {r.x + r.width*0.5, r.y + r.height*0.5}; }
struct Board {
    enum class Source { Catalog, PortableFile };
    Rig rig;
    const CatalogEntry* example = FindExample(cpu8::Example);
    const pxVec2 size{1280,720};
    explicit Board(Source source = Source::Catalog) {
        rig.Game().GetPanel().SetNumberToolsVisible(false);
        CHECK(example && example->Bundle());
        if (!example) return;
        if (source == Source::Catalog) {
            rig.Game().OpenCatalog(CatalogPage::Examples);
            for (char c : std::string("8-bit cpu")) rig.input.AddTextInput(c);
            rig.Frame();
            CHECK(rig.Game().Catalog().Matches() == 1);
            rig.Press(Key::Enter);
        } else {
            // TestMain supplies a private profile. The release filename differs from the root name.
            const auto path = SavesFolder("LogicSandbox") / "bundles" / "LogicSandbox-CPU8.json";
            std::filesystem::create_directories(path.parent_path());
            std::filesystem::copy_file(example->File(), path);
            rig.PressWithControl(Key::O);
            CHECK(rig.Game().IsLoadMenuOpen());
            const auto& saves = rig.Game().Saves();
            for (std::size_t i = 0; i < saves.size(); ++i) {
                if (saves[i].path != path) continue;
                CHECK(saves[i].bundle && saves[i].whole && saves[i].name == cpu8::Example);
                rig.ClickSave(i);
                break;
            }
            CHECK(!rig.Game().IsLoadMenuOpen());
        }
        CHECK(rig.Game().Lesson() == example);
        CHECK(cpu8::HasBoard(rig.world));
        Settle();
    }
    void Settle() {
        for (int i = 0; i < 100; ++i) {
            rig.Run(2);
            if (cpu8::Settled(rig.world)) return;
        }
        CHECK(false);
    }
    pixie::Entity Find(std::string_view label) {
        for (const auto [id,p] : rig.world.Registry().view<const Piece>(entt::exclude<Inside>).each())
            if (p.label == label) return rig.world.Wrap(id);
        CHECK(false);
        return {};
    }
    void Click(std::string_view label) {
        auto e = Find(label);
        if (e) rig.Click(rig.Screen(e.Get<pixie::Transform2D>().position));
        Settle();
    }
    void Tick() { rig.Press(Key::F6); Settle(); }
    bool Read(std::string_view name) { return OutputOf(Find(name)); }
    int Byte(std::string_view name) {
        int value = 0;
        for (int i=0; i<8; ++i) if (Read(std::format("{}{}", name, i))) value |= 1<<i;
        return value;
    }
    void Check(int a, int out) {
        int actualA = Byte("A"), actualOut = Byte("OUT");
        if (actualA != a || actualOut != out) {
            std::fprintf(stderr,"Expected %i/%i, got %i/%i\n", a, out, actualA, actualOut);
            for (const auto& [label,value] : ReadLesson(rig.world, *example).rows)
                std::fprintf(stderr,"%s %s\n", label.c_str(), value.c_str());
        }
        CHECK(a == actualA && out == actualOut);
    }
    std::string Field(std::string_view name) {
        for (const auto& [key,value] : ReadLesson(rig.world, *example).rows)
            if (key == name) return value;
        return {};
    }
    void Type(std::string_view source) {
        rig.PressWithControl(Key::A);
        for (const char c : source) {
            if (c == '\n') {
                rig.input.SetKey(static_cast<int>(Key::Enter), true);
                rig.input.SetKey(static_cast<int>(Key::Enter), false);
            } else rig.input.AddTextInput(c);
        }
        rig.Frame();
    }
    void Replace(std::string_view source) {
        rig.Press(Key::P);
        Type(source);
        CHECK(rig.project.ProgramEditor().Program());
        rig.PressWithControl(Key::Enter);
        CHECK(!rig.project.ProgramEditor().IsOpen());
        Settle();
    }
    void RunUntilHalt() {
        rig.Press(Key::F5);
        CHECK(rig.Game().cpuRunning);
        for (int i=0; i<120 && rig.Game().cpuRunning; ++i) rig.Run(15);
        CHECK(!rig.Game().cpuRunning);
        CHECK(Read("HALT"));
    }
};
}

TEST(Cpu8BoardImportsClocksAndServicesAnInterrupt) {
    Board b;
    b.Check(0,0);
    CHECK(b.Field("Fetch") == "00  LDI 200" && b.Field("Decode") == "empty");
    b.Click("CLK");
    CHECK(b.Field("Decode") == "00  LDI 200");
    b.Tick();
    CHECK(b.Field("Execute") == "00  LDI 200" && b.Field("Decode") == "01  ADDI 42");
    b.Tick(); b.Check(200,0);
    b.Click("IRQ0");
    b.Tick(); b.Check(242,0);
    CHECK(b.Read("PEND") && b.Read("FLUSH"));
    b.Click("IRQ0");
    b.Tick();
    CHECK(b.Read("ISR") && b.Field("Fetch") == "FC  JMP 0x20" && b.Field("IRQ") == "return 02");
    CHECK(!b.Read("PEND") && !b.Read("IV") && !b.Read("EV"));
    for (int i=0; i<3; ++i) b.Tick();
    CHECK(b.Field("Fetch") == "20  LDI 99");
    for (int i=0; i<5; ++i) b.Tick();
    b.Check(99,99);
    b.Tick(); b.Check(242,99);
    CHECK(!b.Read("ISR") && b.Field("Fetch") == "02  ST 0");
    b.RunUntilHalt();
    b.Check(243,243);
    b.Click("CLR"); b.Check(0,0);
    CHECK(b.Field("Fetch") == "00  LDI 200");
}

TEST(Cpu8PortableFileOpensFromLoadAndRunsTheQuickStart) {
    Board b(Board::Source::PortableFile);
    auto& rig = b.rig;
    const auto& editor = rig.project.ProgramEditor();
    rig.Press(Key::P);
    CHECK(editor.IsOpen() && editor.Source() == cpu8::InterruptProgram);
    rig.Click(Middle(cpu8::ProgramEditor::Button(b.size,5)));
    CHECK(editor.Source().empty());
    b.Type(".op TICK 1 ADD 1 OUT\nLDI 41\nTICK\nHALT");
    CHECK(editor.Program() && editor.Program().controls[1] == 0xa01);
    CHECK(editor.Program().code[0] == 0x129 && editor.Program().code[1] == 1);
    rig.PressWithControl(Key::Enter);
    CHECK(!editor.IsOpen());
    b.Settle();
    b.RunUntilHalt();
    b.Check(42,42);
}

TEST(Cpu8BoardEditorCompilesCustomOperationsAndKeepsSourceOnReload) {
    Board b;
    auto& rig = b.rig;
    const auto& editor = rig.project.ProgramEditor();
    rig.Click(Middle(Cpu8Button(b.size,0)));
    CHECK(editor.IsOpen() && editor.Source() == cpu8::InterruptProgram);
    b.Type("LDI 256");
    rig.PressWithControl(Key::Enter);
    CHECK(editor.IsOpen() && !editor.Program() && editor.Program().errorLine == 0);
    CHECK(cpu8::FindRom(rig.world).Get<Chip>().assembly == cpu8::InterruptProgram);
    rig.Press(Key::Escape);
    CHECK(!editor.IsOpen());
    rig.Press(Key::P);
    rig.Click(Middle(cpu8::ProgramEditor::Button(b.size,4)));
    CHECK(editor.Source() == cpu8::CustomProgram);
    rig.Click(Middle(cpu8::ProgramEditor::Button(b.size,0)));
    CHECK(!editor.IsOpen());
    b.Settle();
    CHECK(b.Field("Fetch") == "00  LDI 1");
    b.Tick(); b.Tick(); b.Tick(); b.Check(1,0);
    b.Tick(); b.Check(129,129);
    b.Tick(); b.Check(3,3);
    CHECK(b.Read("HALT"));
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "saved-cpu";
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "rotate example", folder).ok);
    b.Replace(cpu8::FirstProgram);
    b.RunUntilHalt();
    b.Check(242,242);
    CHECK(SaveToLibrary(rig.world, rig.types, {}, "sum example", folder).ok);
    rig.PressWithControl(Key::Z);
    CHECK(cpu8::FindRom(rig.world).Get<Chip>().assembly == cpu8::CustomProgram);
    rig.PressWithControl(Key::Y);
    CHECK(cpu8::FindRom(rig.world).Get<Chip>().assembly == cpu8::FirstProgram);
    // A different program saved later must not change the earlier library dependency.
    int loaded = 0;
    for (const auto& save : ListSaves(folder)) {
        if (save.name != "rotate example") continue;
        Rig fresh;
        std::vector<pixie::Entity> added;
        const auto report = LoadFromLibrary(fresh.world,fresh.types,save,{0,0},added);
        CHECK(report.ok);
        const auto rom = cpu8::FindRom(fresh.world);
        CHECK(rom && rom.Get<Chip>().assembly == cpu8::CustomProgram);
        ++loaded;
    }
    CHECK(loaded == 2);
}

TEST(Cpu8BoardAssemblesLoopsAndReplacesTheControlMatrix) {
    Board b;
    b.Replace(".op STEP 1 SUB 1 OUT\nLDI 3\nloop: STEP\nJNZ loop\nHALT");
    b.Tick(); b.Tick(); b.Tick(); b.Check(3,0);
    b.Tick(); b.Check(2,2);
    b.Tick();
    CHECK(b.Field("Fetch") == "01  STEP");
    b.RunUntilHalt();
    b.Check(0,0);
    b.Replace(".op STEP 1 SET 17 OUT\nSTEP\nHALT");
    b.RunUntilHalt();
    b.Check(17,17);
}

TEST(Cpu8BoardInterruptInABubbleRetriesDecode) {
    Board b;
    for (int i=0; i<5; ++i) b.Tick();
    CHECK(b.Read("HAZ") && b.Field("Decode") == "04  TICK");
    b.Click("IRQ0"); b.Tick(); b.Click("IRQ0");
    CHECK(!b.Read("EV") && b.Read("IV") && b.Read("PEND"));
    b.Tick();
    CHECK(b.Field("IRQ") == "return 04" && b.Field("Fetch") == "FC  JMP 0x20");
    b.RunUntilHalt();
    b.Check(243,243);
}

TEST(Cpu8BoardMasksPrioritizesAndKeepsPendingInterrupts) {
    Board b;
    b.Replace(".vector 0 low\n.vector 3 high\nLDI 200\nHALT\n.org 48\nlow: LDI 5\nOUT\nIRET\nhigh: LDI 9\nOUT\nIRET");
    b.Click("IE"); b.Click("WAIT"); b.Click("IRQ0"); b.Click("IRQ3");
    b.Tick(); b.Click("IRQ0"); b.Click("IRQ3");
    CHECK(b.Read("PEND") && !b.Read("ISR") && !b.Read("IV"));
    b.Click("IE"); b.Tick();
    CHECK(!b.Read("ISR") && !b.Read("FLUSH") && b.Read("PEND"));
    b.Click("WAIT"); b.Tick();
    CHECK(b.Read("ISR") && b.Read("PEND") && b.Field("Fetch") == "FF  JMP 0x33");
    for (int i=0; i<7; ++i) b.Tick();
    b.Check(9,9);
    CHECK(b.Read("PEND") && b.Read("ISR"));
    b.Tick();
    CHECK(!b.Read("ISR") && b.Read("PEND"));
    b.Tick();
    CHECK(b.Read("ISR") && !b.Read("PEND") && b.Field("Fetch") == "FC  JMP 0x30");
    b.RunUntilHalt();
    b.Check(200,5);
}

TEST(Cpu8BoardBranchesAcrossPagesUsesAllBanksAndReturnsToTheRightByte) {
    Board b;
    b.Replace("JMP start\nST 0\nHALT\n.org 14\nstart: LDI 255\nCALL routine\nADDI 1\nJZ ok\nLDI 9\n"
              "ok: ST 0\nLDI 4\nST 4\nLDI 8\nST 8\nLDI 12\nST 12\nLD 4\nOUT\nLD 8\nHALT\n"
              ".org 144\nroutine: XORI 15\nANDI 240\nADDI 15\nRET");
    for (int i=0; i<3; ++i) b.Tick();
    CHECK(b.Field("Fetch") == "0E  LDI 255");
    for (int i=0; i<4; ++i) b.Tick();
    CHECK(b.Field("Fetch") == "90  XORI 15");
    for (int i=0; i<6; ++i) b.Tick();
    CHECK(b.Field("Fetch") == "10  ADDI 1");
    b.Check(255,0);
    for (int i=0; i<4; ++i) b.Tick();
    CHECK(b.Field("Fetch") == "13  ST 0");
    b.RunUntilHalt();
    b.Check(8,4);
}

TEST(Cpu8BoardInstructionWordsDefineEveryCustomSlotAndWrapAt255) {
    Board b;
    b.Replace(".op ONE 1 SET 255\n.op TWO 2 ADD 2\n.op THREE 3 SUB 2\n.op FOUR 4 AND 85\n"
              ".op FIVE 5 XOR 80\n.op SIX 6 OR 128\n.op SEVEN 15 ROL OUT\nJMP 248\nHALT\n"
              ".org 248\nONE\nTWO\nTHREE\nFOUR\nFIVE\nSIX\nSEVEN\nNOP");
    for (int i=0; i<5; ++i) b.Tick();
    constexpr std::array results{255,1,255,85,5,133,11,11};
    for (std::size_t i=0; i<results.size(); ++i) {
        b.Tick();
        b.Check(results[i],i>=6 ? 11 : 0);
        if (i == 5) CHECK(b.Field("Fetch") == "00  JMP 0xF8");
    }
    CHECK(b.Field("Execute") == "00  JMP 0xF8");
}

TEST(Cpu8StandaloneCircuitRunsWithoutSourceOrEditor) {
    std::ifstream input(FindExample(cpu8::Example)->File());
    auto bundle = nlohmann::json::parse(input);
    CHECK(bundle.contains("license"));
    // Only gates and wires should be required to run the portable CPU.
    for (auto& doc : bundle.at("circuits")) {
        for (auto& part : doc.at("entities")) {
            auto& fields = part.at("components");
            if (fields.contains("Chip")) fields.at("Chip").erase("assembly");
        }
    }
    logic_circuit::Circuit copy;
    auto loaded = copy.LoadBundle(bundle.dump());
    if (!loaded) std::fprintf(stderr,"Portable CPU: %s\n",loaded.error.c_str());
    CHECK(static_cast<bool>(loaded));
    if (!loaded) return;
    using Kind = logic_circuit::EndpointKind;
    auto endpoint = [&](std::string_view label, Kind kind) {
        for (const auto& e : copy.Endpoints())
            if (e.chip.empty() && label == e.label && kind == e.kind) return e.id;
        CHECK(false);
        return logic_circuit::EndpointId{};
    };
    auto pulse = [&](std::string_view name) {
        const auto pin = endpoint(name,Kind::Button);
        CHECK(copy.SetButtonHeld(pin,true));
        CHECK(copy.Step(420));
        CHECK(copy.SetButtonHeld(pin,false));
        CHECK(copy.Step(220));
    };
    auto read = [&](std::string_view label) {
        std::array<std::uint8_t,1> value{};
        CHECK(copy.ReadSignals(endpoint(label, Kind::Indicator), value));
        return value[0];
    };
    auto octet = [&](std::string_view name) {
        int value = 0;
        for (int i=0; i<8; ++i) value |= read(std::format("{}{}",name,i)) << i;
        return value;
    };
    CHECK(copy.Step());
    pulse("CLR");
    constexpr std::array expected{0,0,200,242,242,242,242,243};
    for (int i=0; i<8; ++i) {
        pulse("CLK");
        CHECK(octet("A") == expected[i]);
        CHECK(read("HAZ") == (i==4));
        CHECK(read("HALT") == (i==7));
        CHECK(octet("OUT") == (i==7 ? 243 : 0));
    }
}

TEST(Cpu8AssembledMatrixDrivesEveryAddressAndControlRow) {
    std::string source;
    for (int i=1; i<16; ++i) source += std::format(".op TEST{} {} XOR {} OUT\n",i,i,i*11);
    for (int i=0; i<256; ++i) source += std::format(".word {}\n",((i*7%16)<<8) | (i^0xa5));
    const auto image = cpu8::Assemble(source);
    CHECK(image);
    Rig rig;
    auto rom = cpu8::BuildRom(rig.world,image,source,{0,0});
    CHECK(rom);
    if (!rom) return;
    std::array<pixie::Entity,8> pins;
    for (int bit=0; bit<8; ++bit) {
        pins[bit] = CreatePiece(rig.world,K::In,{-620.,(bit-3.5)*50});
        CreateWire(rig.world,pins[bit],rom,bit,{});
    }
    PlaceContents(rig.world,nullptr);
    for (int address=0; address<256; ++address) {
        for (int bit=0; bit<8; ++bit) {
            pins[bit].Get<Piece>().on = (address & (1<<bit)) != 0;
            MarkPieceDirty(pins[bit]);
        }
        StepSignals(rig.world,Rig::kStep,220);
        int data = 0, ctrl = 0;
        for (int i=0; i<12; ++i) {
            if (OutputOf(rom,i)) data |= 1<<i;
            if (OutputOf(rom,12+i)) ctrl |= 1<<i;
        }
        CHECK(data == image.code[address]);
        CHECK(ctrl == image.controls[image.code[address] & 15]);
    }
}

TEST(Cpu8PublishedSourceFilesMatchTheEditorAndGuide) {
    auto load = [](const char* name) {
        std::ifstream file(CatalogFolder().parent_path() / "programs" / name);
        CHECK(file.good());
        std::string text;
        for (std::string line; std::getline(file,line); ) {
            if (!text.empty()) text.push_back('\n');
            text += line;
        }
        return text;
    };
    CHECK(load("first-sum.asm") == cpu8::FirstProgram);
    CHECK(load("interrupts.asm") == cpu8::InterruptProgram);
    CHECK(load("custom.asm") == cpu8::CustomProgram);
    const auto program = cpu8::Assemble(load("countdown.asm"));
    CHECK(program && program.controls[1] == 0xb01 && program.code[252] == 0x820);
    constexpr std::array main{0x103,0x001,0xa01,0xf00};
    constexpr std::array handler{0x163,0xd00,0xe00};
    for (std::size_t i=0;i<main.size();++i) CHECK(program.code[i] == main[i]);
    for (std::size_t i=0;i<handler.size();++i) CHECK(program.code[i+32] == handler[i]);
}
