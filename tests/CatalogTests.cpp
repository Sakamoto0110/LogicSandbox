#include "CatalogBench.hpp"
#include "LessonPanel.hpp"
#include "ProcessorHints.hpp"
#include "Calculator.hpp"
#include "Catalog.hpp"
#include "Check.hpp"
#include "Rig.hpp"

#include <array>
#include <bit>
#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace {
using K = PieceKind;
using Key = pixie::Key;
using E = pixie::Entity;

pxPoint Center(pxRect r) { return {r.x + r.width / 2, r.y + r.height / 2}; }

E Find(Rig& rig, K kind, std::string_view label = {}, bool nested = false) {
    E found;
    rig.world.Each<const Piece>([&](E e, const Piece& p) {
        if (p.kind == kind && p.label == label && (nested || !e.Has<Inside>())) found = e;
    });
    CHECK(found);
    return found;
}

void Toggle(Rig& rig, E entity) {
    if (entity) rig.Click(rig.Screen(entity.Get<pixie::Transform2D>().position));
}

bool Pick(Rig& rig, const CatalogEntry& entry) {
    auto& browser = rig.Game().Catalog();
    rig.Press(Key::C);
    if (!browser.IsOpen()) return false;
    rig.Click(Center(browser.TabRect(entry.page)));
    for (std::size_t i = 0; i <= browser.Matches() / browser.Capacity(); ++i) {
        if (auto r = browser.EntryRect(entry)) {
            rig.Click(Center(*r));
            return true;
        }
        rig.Press(Key::PageDown);
    }
    return false;
}

void Search(Rig& rig, std::string_view text) {
    for (const auto c : text) rig.input.AddTextInput(static_cast<char32_t>(c));
    rig.Frame();
}

using catalog_test::Bench;
}

TEST(CatalogPlayerIgnoresLastEvenWithAValidSavedCircuit) {
    const auto root = SavesFolder("LogicSandbox");
    Rig writer;
    BuildDemo(writer);
    CHECK(SaveToLibrary(writer.world, writer.types, {}, "previous session", root).ok);
    RememberLast(root, "previous session");
    LogicSandboxProject project;
    pixie::World world{1};
    pixie::Camera2D camera;
    camera.SetViewport({1280, 720});
    project.Build(world, camera);
    pixie::Input input;
    input.SetKey(static_cast<int>(Key::Enter), true);
    project.BeforeStep(world, camera, input);
    input.EndUpdate();
    project.BeforeStep(world, camera, input);
    CHECK(!project.MenuVisible());
    CHECK(project.GetSandbox().GetPanel().Paused());
    CHECK(world.Registry().storage<Piece>().empty());
    CHECK(!TelemetryOf(world).visible);
    CHECK(LastSaved(root) == "previous session");
    Rig explicitReopen(true);
    explicitReopen.Frame();
    CHECK(explicitReopen.WireCount() == 3);
}

TEST(CatalogEveryComponentPlacesThroughTheBrowserAndCanBeUndone) {
    std::set<PieceKind> kinds;
    std::set<std::string_view> chips;
    for (const auto& entry : CatalogEntries()) {
        if (entry.Example()) continue;
        Rig rig;
        rig.Game().GetPanel().SetNumberToolsVisible(false);
        CHECK(Pick(rig, entry));
        CHECK(!rig.Game().Catalog().IsOpen());
        rig.Click(rig.Screen({0, 0}));
        const auto placed = rig.Game().Selection(rig.world);
        if (placed.size() != 1) { std::fprintf(stderr, "Failed placement: %s\n", std::string(entry.title).c_str()); CHECK(false); continue; }
        const auto e = placed.front();
        if (entry.primitive) {
            CHECK(kinds.insert(*entry.primitive).second);
            CHECK(e.Get<Piece>().kind == *entry.primitive);
        } else {
            CHECK(chips.insert(entry.circuit).second);
            CHECK(e.Has<Chip>() && e.Get<Chip>().name == entry.circuit);
            CHECK(!ContentsOf(rig.world, e).empty());
            CHECK(e.Get<Chip>().documentPath.empty());
            CHECK((entry.circuit == "constant") == PortsOf(rig.world, e).inputs.empty());
            CHECK(!PortsOf(rig.world, e).outputs.empty());
        }
        rig.Run(2);
        rig.Press(Key::Escape);
        CHECK(!rig.Game().CatalogTool() && !rig.Game().Tool());
        rig.PressWithControl(Key::Z);
        CHECK(rig.world.Registry().storage<Piece>().empty() && rig.WireCount() == 0);
    }
    CHECK(kinds.size() == kPieceKindCount - 1);
    CHECK(chips.size() == 137);
}

TEST(CatalogPracticeUsesEveryGateAndChipWithRealWires) {
    int tested = 0;
    int experiments = 0;
    for (const auto& entry : CatalogEntries()) {
        const auto* board = PracticeFor(entry);
        if (!board) continue;
        Rig rig;
        rig.Game().GetPanel().SetNumberToolsVisible(false);
        rig.Game().ChooseCatalogEntry(rig.world, *board);
        rig.Run(3);
        CHECK(rig.Game().Lesson() == board);
        CHECK(!rig.Game().GetPanel().Paused());
        int controls = 0, indicators = 0, leads = 0;
        rig.world.Each<const Piece>([&](E e, const Piece& p) {
            if (e.Has<Inside>()) return;
            if (p.kind == K::In || p.kind == K::Button) ++controls;
            if (p.kind == K::Out) ++indicators;
        });
        rig.world.Each<const Wire>([&](E e, const Wire& w) {
            if (e.Has<Inside>()) return;
            ++leads;
            CHECK(rig.world.Wrap(w.from).Has<Piece>() && rig.world.Wrap(w.to).Has<Piece>());
        });
        CHECK(indicators > 0 && controls + indicators == leads);
        const auto display = ReadLesson(rig.world, *board);
        CHECK(!display.rows.empty() && display.rows.size() <= 6);
        if (const auto hint = ProcessorHint(board->circuit); !hint.empty()) {
            CHECK(display.tip == hint);
            ++experiments;
        }
        ++tested;
    }
    CHECK(tested == 145);
    CHECK(experiments == 48);
}

TEST(CatalogPracticeSearchAcrossTiersAndMouseActivation) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    rig.Press(Key::C);
    auto& browser = rig.Game().Catalog();
    Search(rig, "fpu");
    CHECK(browser.Page() == CatalogPage::Basic && browser.Matches() == 0);
    rig.Press(Key::Tab);
    CHECK(browser.Page() == CatalogPage::Intermediate && browser.Search() == "fpu");
    rig.Press(Key::Tab);
    CHECK(browser.Page() == CatalogPage::Advanced && browser.Matches() == 1);
    for (const auto& part : CatalogEntries()) {
        if (part.circuit != "fpu") continue;
        const auto button = browser.TryRect(part);
        CHECK(button.has_value());
        if (button) rig.Click(Center(*button));
    }
    rig.Run(90);
    CHECK(rig.Game().Lesson() == FindExample("try fpu"));
    const auto* lesson = rig.Game().Lesson();
    if (!lesson) return;
    const auto stats = ReadLesson(rig.world, *lesson);
    CHECK(stats.rows.size() == 5 && stats.rows[2].second == "0101   3");
    rig.Press(Key::C); Search(rig, "and");
    rig.input.SetKey(static_cast<int>(Key::LeftShift), true);
    rig.Press(Key::Enter);
    rig.input.SetKey(static_cast<int>(Key::LeftShift), false);
    CHECK(browser.Confirming());
    rig.Press(Key::Enter); rig.Run(30);
    CHECK(rig.Game().Lesson() == FindExample("try AND"));
    Toggle(rig, Find(rig, K::In, "A")); Toggle(rig, Find(rig, K::In, "B")); rig.Run(30);
    const auto y = Find(rig, K::Out, "Y");
    CHECK(y && OutputOf(y));
}

TEST(CatalogPracticeCanBeSavedAndReloadedFromItsOwnBundle) {
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "practice-copy";
    Rig rig;
    const auto* fixture = FindExample("try ram 4x4");
    CHECK(fixture);
    if (!fixture) return;
    rig.Game().ChooseCatalogEntry(rig.world, *fixture);
    rig.Run(60);
    const auto controls = rig.WireCount();
    const auto save = SaveToLibrary(rig.world, rig.types, {}, "my memory", folder);
    if (!save.ok) std::fprintf(stderr, "%s\n", save.message.c_str());
    CHECK(save.ok);
    Rig restored;
    const SaveInfo package{folder / "bundles" / "my memory.json", "my memory", "bundles", true, true};
    std::vector<E> placed;
    CHECK(LoadFromLibrary(restored.world, restored.types, package, {0, 0}, placed).ok);
    CHECK(restored.WireCount() == controls);
    if (placed.empty()) return;
    const auto operate = [&](K kind, std::string_view label) {
        Toggle(restored, Find(restored, kind, label)); restored.Run(120);
    };
    restored.Game().GetPanel().SetNumberToolsVisible(false);
    restored.Run(20);
    operate(K::Button, "CLR"); operate(K::In, "D2"); operate(K::In, "WE"); operate(K::Button, "CLK");
    const auto q = Find(restored, K::Out, "Q2");
    CHECK(q && OutputOf(q));
}

TEST(CatalogMenusAndToolbarFitAndLargeImportCanBeCancelledBeforeLoading) {
    for (const auto size : {pxVec2(640, 360), pxVec2(800, 600), pxVec2(1280, 720)}) {
        for (int i = 0; i < kActionCount; ++i) {
            const auto r = Sandbox::ButtonRect(static_cast<Action>(i), size.x);
            CHECK(r.x >= 0 && r.y >= 0 && r.x + r.width <= size.x && r.y + r.height <= size.y);
        }
        for (int i = 0; i < 4; ++i) {
            const auto r = LogicSandboxProject::MenuButtonRect(size, i);
            CHECK(r.x >= 0 && r.y >= 0 && r.x + r.width <= size.x && r.y + r.height <= size.y);
        }
    }
    Rig rig;
    rig.project.SetMenusEnabled(true);
    rig.Click(Center(LogicSandboxProject::MenuButtonRect({1280, 720}, 2)));
    CHECK(rig.Game().Catalog().IsOpen() && rig.Game().Catalog().Page() == CatalogPage::Examples);
    Search(rig, "modular");
    rig.Press(Key::Enter);
    rig.Press(Key::Escape);
    rig.Run(10);
    CHECK(!rig.Game().Lesson() && rig.world.Registry().storage<Piece>().empty());
    CHECK(!rig.project.MenuVisible());
}

TEST(CatalogSearchKeyboardAndModalInputRespectTheCanvas) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    rig.Click(Center(Sandbox::CatalogButton({1280, 720})));
    auto& browser = rig.Game().Catalog();
    CHECK(browser.IsOpen() && browser.Page() == CatalogPage::Basic);
    rig.Press(Key::Tab);
    CHECK(browser.Page() == CatalogPage::Intermediate);
    const auto zoom = rig.camera.Zoom();
    rig.input.AddScroll({0, -1});
    rig.Frame();
    CHECK(rig.camera.Zoom() == zoom);
    rig.Press(Key::End);
    Search(rig, "no such component");
    CHECK(browser.Matches() == 0);
    rig.Press(Key::Enter);
    CHECK(browser.IsOpen());
    rig.Press(Key::Delete);
    Search(rig, "RaM 4x4");
    CHECK(browser.Matches() == 1);
    rig.Press(Key::Enter);
    CHECK(!browser.IsOpen() && rig.Game().CatalogTool() && rig.Game().CatalogTool()->circuit == "ram 4x4");
    CHECK(rig.world.Registry().storage<Piece>().empty());
    rig.Press(Key::Escape);
    rig.PressWithControl(Key::C);
    CHECK(!browser.IsOpen());
    rig.Press(Key::C);
    rig.Press(Key::Escape);
    CHECK(!browser.IsOpen() && !rig.Game().CatalogTool());
    for (const auto size : {pixie::FramebufferSize{640, 360}, {960, 540}, {1920, 1080}}) {
        browser.SetViewport(size);
        browser.Open(CatalogPage::Advanced);
        CHECK(browser.Capacity() > 0);
        for (const auto& entry : CatalogEntries()) {
            if (const auto cell = browser.EntryRect(entry)) {
                CHECK(cell->x >= 0 && cell->y >= 0 && cell->x + cell->width <= size.width && cell->y + cell->height <= size.height);
            }
        }
    }
}

TEST(CatalogWelcomeAndExampleConfirmationPreservePlayerWork) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    const auto root = SavesFolder("LogicSandbox");
    const auto last = LastSaved(root);
    const auto count = ListSaves(root).size();
    rig.Game().GetPanel().TogglePause();
    rig.Click(Center(Sandbox::WelcomeButton({1280, 720}, true)));
    CHECK(!rig.Game().GetPanel().Paused());
    CHECK(rig.Game().Lesson() == FindExample("first light"));
    CHECK(rig.WireCount() == 3);
    rig.Run(60);
    const auto lamp = Find(rig, K::Lamp, "Light");
    CHECK(lamp && !OutputOf(lamp));
    Toggle(rig, Find(rig, K::Power, "B"));
    rig.Run(60);
    CHECK(lamp && OutputOf(lamp));
    const auto example = FindExample("hold a bit");
    CHECK(example && Pick(rig, *example));
    auto& browser = rig.Game().Catalog();
    CHECK(browser.Confirming());
    rig.Click(Center(browser.ConfirmRect(false)));
    CHECK(browser.IsOpen() && !browser.Confirming() && lamp.IsAlive());
    rig.Press(Key::Enter);
    CHECK(browser.Confirming());
    rig.Click(Center(browser.ConfirmRect(true)));
    CHECK(!browser.IsOpen() && !lamp.IsAlive() && rig.Game().Lesson() == example);
    rig.PressWithControl(Key::Z);
    CHECK(rig.WireCount() == 3 && !rig.Game().Lesson());
    CHECK(LastSaved(root) == last && ListSaves(root).size() == count);
}

TEST(CatalogAllSmallExamplesResolveAndReset) {
    int loaded = 0;
    for (const auto& entry : CatalogEntries()) {
        if (!entry.Example() || entry.Bundle()) continue;
        Rig rig;
        rig.Game().GetPanel().SetNumberToolsVisible(false);
        CHECK(Pick(rig, entry));
        CHECK(rig.Game().Lesson() == &entry && rig.WireCount() > 0);
        rig.Run(4);
        rig.world.Each<const Wire>([&](E, const Wire& w) {
            CHECK(rig.world.Wrap(w.from).Has<Piece>() && rig.world.Wrap(w.to).Has<Piece>());
        });
        rig.PressWithControl(Key::N);
        CHECK(!rig.Game().Lesson() && rig.world.Registry().storage<Piece>().empty());
        ++loaded;
    }
    CHECK(loaded == 12);
}

TEST(CatalogSelectorsAndDecoderFollowEveryInputCombination) {
    Bench mux("mux 2"), demux("demux 2"), decode("decoder 2 to 4"), mux4("mux 4");
    for (int v = 0; v < 8; ++v) {
        const bool a = (v & 1) != 0, b = (v & 2) != 0, s = (v & 4) != 0;
        mux.Set("A", a); mux.Set("B", b); mux.Set("S", s); mux.Settle();
        CHECK(mux.Read("Y") == (s ? b : a));
        demux.Set("D", a); demux.Set("S", s); demux.Settle();
        CHECK(demux.Read("Y0") == (a && !s) && demux.Read("Y1") == (a && s));
    }
    for (int address = 0; address < 4; ++address) {
        decode.Word("A", address, 2); decode.Settle();
        CHECK(decode.Value("Y") == (1 << address));
        mux4.Word("S", address, 2);
        for (int word = 0; word < 16; ++word) {
            mux4.Word("D", word); mux4.Settle();
            CHECK(mux4.Read("Y") == ((word & (1 << address)) != 0));
        }
    }
}

TEST(CatalogArithmeticComparisonAndBorrowAreBitAccurate) {
    Bench comp("compare 1"), half("half subtractor"), full("full subtractor"), add("add sub 4");
    for (int i = 0; i < 8; ++i) {
        int a = i & 1, b = (i >> 1) & 1, borrow = (i >> 2) & 1;
        for (auto* bench : {&comp, &half, &full}) {
            bench->Set("A", a != 0); bench->Set("B", b != 0); bench->Settle();
        }
        full.Set("Bin", borrow != 0); full.Settle();
        CHECK(comp.Read("LT") == (a < b) && comp.Read("EQ") == (a == b) && comp.Read("GT") == (a > b));
        CHECK(half.Read("D") == (a != b) && half.Read("Borrow") == (a < b));
        CHECK(full.Read("D") == (((a - b - borrow) & 1) != 0) && full.Read("Bout") == (a < b + borrow));
    }
    for (int v = 0; v < 512; ++v) {
        const int a = v & 15, b = (v >> 4) & 15;
        const bool sub = v >= 256;
        add.Word("A", a); add.Word("B", b); add.Set("SUB", sub); add.Settle();
        CHECK(add.Value("S") == ((sub ? a - b : a + b) & 15));
        CHECK(add.Read("Cout") == (sub ? a >= b : a + b > 15));
    }
}

TEST(CatalogFlipFlopAndLoadRegisterObserveClockEdges) {
    Bench jk("jk flip-flop");
    jk.Pulse("CLR");
    CHECK(!jk.Read("Q"));
    jk.Set("J", true); jk.Settle(); jk.Pulse("CLK"); CHECK(jk.Read("Q"));
    jk.Set("J", false); jk.Settle(); jk.Pulse("CLK"); CHECK(jk.Read("Q"));
    jk.Set("K", true); jk.Settle(); jk.Pulse("CLK"); CHECK(!jk.Read("Q"));
    jk.Set("J", true); jk.Settle(); jk.Pulse("CLK"); CHECK(jk.Read("Q"));
    jk.Pulse("CLK"); CHECK(!jk.Read("Q"));
    Bench reg("load register 4");
    reg.Pulse("CLR");
    reg.Word("D", 13); reg.Settle(); reg.Pulse("CLK"); CHECK(reg.Value() == 0);
    reg.Set("LOAD", true); reg.Settle(); reg.Pulse("CLK"); CHECK(reg.Value() == 13);
    reg.Set("LOAD", false); reg.Word("D", 4); reg.Settle(); reg.Pulse("CLK"); CHECK(reg.Value() == 13);
    reg.Pulse("CLR"); CHECK(reg.Value() == 0);
}

TEST(CatalogRamWritesOnlyTheSelectedWordAndRomIsWired) {
    Bench ram("ram 4x4"), second("ram 4x4"), rom("rom 4x4");
    constexpr std::array expected{5, 12, 3, 10};
    constexpr std::array fixed{3, 5, 10, 12};
    ram.Pulse("CLR"); second.Pulse("CLR");
    for (int i = 0; i < 4; ++i) {
        ram.Word("A", i, 2); ram.Word("D", expected[i]); ram.Set("WE", true); ram.Settle();
        CHECK(ram.Value() == 0);
        ram.Pulse("CLK");
        CHECK(ram.Value() == expected[i]);
        rom.Word("A", i, 2); rom.Settle(); CHECK(rom.Value() == fixed[i]);
    }
    ram.Set("WE", false);
    ram.Word("D", 15);
    for (int i : {2, 0, 3, 1}) {
        ram.Word("A", i, 2); ram.Settle(); ram.Pulse("CLK");
        CHECK(ram.Value() == expected[i]);
        second.Word("A", i, 2); second.Settle(); CHECK(second.Value() == 0);
    }
    // Changing an address while CLK remains high must never clock another register.
    ram.Set("CLK", true); ram.Settle();
    ram.Set("WE", true); ram.Word("A", 2, 2); ram.Settle();
    CHECK(ram.Value() == expected[2]);
    ram.Set("CLK", false); ram.Settle();
    ram.Pulse("CLR");
    for (int i = 0; i < 4; ++i) {
        ram.Word("A", i, 2); ram.Settle(); CHECK(ram.Value() == 0);
    }
}

TEST(CatalogRamExampleUsesActualButtonsAndSwitches) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    CHECK(Pick(rig, *FindExample("address memory")));
    rig.Run(50);
    auto read = [&]() {
        int result = 0;
        for (int i = 0; i < 4; ++i) {
            const auto out = Find(rig, K::Out, std::format("Q{}", i));
            if (out && OutputOf(out)) result |= 1 << i;
        }
        return result;
    };
    auto operate = [&](K kind, std::string_view label) { Toggle(rig, Find(rig, kind, label)); rig.Run(180); };
    operate(K::Button, "CLR"); CHECK(read() == 0);
    operate(K::In, "WE"); operate(K::Button, "CLK"); CHECK(read() == 5);
    operate(K::In, "A0"); CHECK(read() == 0);
    operate(K::In, "D3"); operate(K::Button, "CLK"); CHECK(read() == 13);
    operate(K::In, "A0"); CHECK(read() == 5);
    operate(K::Button, "CLR"); CHECK(read() == 0);
}

TEST(CatalogCalculatorImportsOnDemandAndCalculatesWithPhysicalControls) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    const auto example = FindExample("modular calculator");
    CHECK(example && Pick(rig, *example));
    if (rig.Game().Lesson() != example) { CHECK(false); return; }
    rig.Run(1);
    const auto pad = Find(rig, K::Pinpad);
    const auto ac = Find(rig, K::Button, "AC"), compute = Find(rig, K::Button, "compute");
    const auto sub = Find(rig, K::Power, "SUB"), display = Find(rig, K::Display8, "=", true);
    if (!pad || !ac || !sub || !compute || !display) return;
    CHECK(calculator::Settle(rig, pad, 6000));
    CHECK(calculator::ShownSigned(rig, display) == 0);
    const auto key = [&](int digit) {
        const auto at = BoxPoint(pad.Get<pixie::Transform2D>(), PinpadKey(digit).center);
        rig.Click(rig.Screen(at));
    };
    Toggle(rig, ac);
    CHECK(calculator::Settle(rig, pad, 6000));
    for (int digit : {1, 2, kPinpadOk, 3, kPinpadOk}) key(digit);
    CHECK(calculator::Settle(rig, pad, 6000));
    Toggle(rig, compute);
    CHECK(calculator::Settle(rig, pad, 6000));
    CHECK(calculator::ShownSigned(rig, display) == 15);
    Toggle(rig, sub); Toggle(rig, compute);
    CHECK(calculator::Settle(rig, pad, 6000));
    CHECK(calculator::ShownSigned(rig, display) == 9);
}
