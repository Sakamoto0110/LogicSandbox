#include "Adder.hpp"
#include "CalculatorDemo.hpp"
#include "Telemetry.hpp"
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
namespace {
void Require(bool condition, std::string_view message) { if (!condition) throw std::runtime_error(std::string(message)); }
void Write(const std::filesystem::path& path, const Json& value) {
    std::ofstream file(path); file << value.dump(2) << '\n'; Require(file.good(), "cannot write checkpoint");
}
std::string Fingerprint(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    Require(file.good(), "missing checkpoint artifact");
    std::uint64_t hash = 14695981039346656037ull;
    char buffer[8192];
    while (file.read(buffer, sizeof buffer) || file.gcount())
        for (std::streamsize i = 0; i < file.gcount(); ++i) { hash ^= static_cast<unsigned char>(buffer[i]); hash *= 1099511628211ull; }
    return std::format("{:016x}", hash);
}
pxPoint Middle(const pxRect& r) { return {r.x + r.width * 0.5, r.y + r.height * 0.5}; }
void Emit(const std::filesystem::path& root, std::string_view stage, std::string_view event, Json details = Json::object()) {
    details["event"] = event;
    std::ofstream file(root / stage / "events.jsonl", std::ios::app);
    file << details.dump() << '\n';
    Require(file.good(), "cannot write telemetry event");
    std::cerr << stage << ": " << event << '\n';
}
Json Snapshot(Rig& rig) {
    SampleTelemetry(rig.world);
    const auto& t = TelemetryOf(rig.world);
    return {{"pieces", t.pieces}, {"wires", t.wires}, {"chips", t.chips}, {"depth", t.depth},
        {"dirty", t.dirty}, {"moving_wires", t.moving}, {"pending_wire_events", t.pending}, {"settled", t.settled},
        {"steps", t.steps}, {"circuit_seconds", t.simulatedSeconds}, {"simulation_cpu_ms", t.simulation.totalMs},
        {"simulation_batch_peak_ms", t.simulation.peakMs}, {"update_cpu_ms", t.update.totalMs}, {"observer_peak_ms", t.observer.peakMs}};
}

// Builders supply real gates and wires. Packaging then uses Build/selection/Finish/name UI input.
pixie::Entity Package(Rig& rig, std::string_view name, bool device = false) {
    double minX = 1e30, minY = 1e30, maxX = -1e30, maxY = -1e30;
    for (const auto e : adder::TopPieces(rig)) for (const auto p : GeometryOf(e)->body) {
        minX = std::min(minX, p.x); minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x); maxY = std::max(maxY, p.y);
    }
    Require(maxX >= minX, "empty construction");
    minX -= 64; minY -= 64; maxX += 64; maxY += 64;
    rig.camera.SetCenter({(minX + maxX) * 0.5, (minY + maxY) * 0.5});
    rig.camera.SetZoom(std::min(0.9, std::min(850.0 / (maxX - minX), 380.0 / (maxY - minY))));
    rig.Click(Middle(Sandbox::ButtonRect(Action::Build)));
    rig.DragTo(rig.Screen({minX, minY}), rig.Screen({maxX, maxY}));
    const auto chip = EditingChip(rig.world);
    if (!chip) {
        const auto selected = rig.Game().Selection(rig.world);
        for (const auto e : adder::TopPieces(rig)) {
            const auto at = e.Get<pixie::Transform2D>().position;
            const bool chosen = std::find(selected.begin(), selected.end(), e) != selected.end();
            std::cerr << "selection " << e.Get<Piece>().label << " " << at.x << "," << at.y << " chosen=" << chosen << '\n';
        }
        std::cerr << "bounds " << minX << "," << minY << " -> " << maxX << "," << maxY << '\n';
    }
    Require(static_cast<bool>(chip), "Build selection did not enter chip editor: " + rig.Game().Message());
    chip.Get<Chip>().device = device;
    // Keep the published component compact; the full authored circuit remains inside it.
    if (!device) ResizeChip(rig.world, chip, 192.0, std::max(96.0,
        std::max(chip.Get<Piece>().inputs, chip.Get<Piece>().outputs) * kPinPitch + 32.0));
    rig.Click(Middle(Sandbox::ButtonRect(Action::Build)));
    rig.Click(Middle(Sandbox::ChipSaveButtonRect(1, {1280, 720})));
    while (!rig.Game().TypedName().empty()) rig.Press(pixie::Key::Backspace);
    for (const char c : name) rig.Press(c == ' ' ? pixie::Key::Space : c >= '0' && c <= '9'
        ? static_cast<pixie::Key>('0' + c - '0') : static_cast<pixie::Key>('A' + c - 'a'));
    rig.Press(pixie::Key::Enter);
    Require(!rig.Game().Viewing() && chip.Get<Chip>().locked, "Finish did not commit and lock the chip");
    Require(std::filesystem::is_regular_file(chip.Get<Chip>().documentPath), "chip document was not written");
    return chip;
}

void SetInputs(adder::Demo& demo, std::uint64_t a, std::uint64_t b, bool cin) {
    for (std::size_t i = 0; i < demo.a.size(); ++i) {
        demo.a[i].Get<Piece>().on = ((a >> i) & 1) != 0; MarkPieceDirty(demo.a[i]);
        demo.b[i].Get<Piece>().on = ((b >> i) & 1) != 0; MarkPieceDirty(demo.b[i]);
    }
    demo.cin.Get<Piece>().on = cin; MarkPieceDirty(demo.cin);
}

bool Settle(Rig& rig, pixie::Entity pinpad = {}, int limit = 200000) {
    rig.Run(2);
    const int stride = pinpad ? 16 : 1;
    for (int count = 0; count < limit; count += stride) {
        bool idle = adder::Quiet(rig);
        if (pinpad) {
            const auto& state = pinpad.Get<PieceState>();
            idle = idle && state.phase == 0 && state.presses.empty();
            rig.world.Each<const Piece, const PieceState>([&](pixie::Entity, const Piece& p, const PieceState& s) {
                if (p.kind == PieceKind::Button && s.level) idle = false;
            });
        }
        if (idle) return true;
        rig.Run(stride);
    }
    return false;
}

void AdderStage(const std::filesystem::path& root, int bits, Json& report) {
    const auto templates = root / "templates";
    const std::string name = "adder " + std::to_string(bits);
    Require(bits == 4 ? adder::BuildFour(templates)
        : adder::BuildDouble(templates, "adder " + std::to_string(bits / 2), bits / 2, name), "adder construction failed");
    Emit(root, report["stage"].get<std::string>(), "source_built");
    Rig author(false, false, true);
    const auto file = templates / (name + ".json");
    const auto loaded = PlaceTemplate(author.world, author.types, file, {0, 0});
    Require(loaded.size() == 1, "cannot load constructed chip");
    ExplodeChip(author.world, loaded.front());
    const auto chip = Package(author, name);
    Emit(root, report["stage"].get<std::string>(), "ui_package_saved");
    std::filesystem::copy_file(chip.Get<Chip>().documentPath, root / report["stage"].get<std::string>() / "chip.json");
    std::filesystem::copy_file(chip.Get<Chip>().documentPath, file, std::filesystem::copy_options::overwrite_existing);
    report["authoring"] = {{"flow", "Build selection -> editable chip -> Finish -> Create new -> name"},
        {"document", (root / report["stage"].get<std::string>() / "chip.json").string()}};
    // A new World loads only the authored portable file and exercises independent live instances.
    Rig rig(false, false, true);
    auto demo = adder::BuildDemoOf(rig, templates, name, 0, 0);
    Require(static_cast<bool>(demo.chip), "cannot reload portable chip");
    Require(demo.a.size() == static_cast<std::size_t>(bits), "wrong interface width");
    report["cases"] = Json::array();
    const auto execute = [&](std::uint64_t a, std::uint64_t b, bool cin) {
        const auto before = TelemetryOf(rig.world).steps;
        const auto cpu = TelemetryOf(rig.world).simulation.totalMs;
        SetInputs(demo, a, b, cin);
        const bool settled = Settle(rig);
        const auto actual = adder::ReadWide(demo), expected = a + b + (cin ? 1 : 0);
        report["cases"].push_back({{"a", a}, {"b", b}, {"cin", cin}, {"expected", expected}, {"actual", actual},
            {"settled", settled}, {"steps", TelemetryOf(rig.world).steps - before},
            {"simulation_cpu_ms", TelemetryOf(rig.world).simulation.totalMs - cpu}});
        std::ofstream trace(root / report["stage"].get<std::string>() / "events.jsonl", std::ios::app);
        trace << Json{{"event", "arithmetic_case"}, {"case", report["cases"].back()}}.dump() << '\n';
        Require(settled && actual == expected, "adder arithmetic mismatch or non-settling circuit");
    };
    const std::uint64_t mask = (std::uint64_t{1} << bits) - 1;
    if (bits == 4) for (std::uint64_t a = 0; a <= mask; ++a) for (std::uint64_t b = 0; b <= mask; ++b)
        for (const bool cin : {false, true}) execute(a, b, cin);
    else {
        execute(0, 0, false); execute(mask, 0, true); execute(mask, mask, true);
        for (int bit = 0; bit < bits; ++bit) execute((std::uint64_t{1} << bit) - 1, 1, false);
        std::uint64_t seed = 0x93ac27;
        for (int i = 0; i < 64; ++i) {
            seed = seed * 6364136223846793005ull + 1; const auto a = (seed >> 17) & mask;
            seed = seed * 6364136223846793005ull + 1; execute(a, (seed >> 17) & mask, (i & 1) != 0);
        }
    }
    execute(bits == 4 ? 9 : 100, bits == 4 ? 6 : 55, false);
    report["telemetry"] = Snapshot(rig);
    Require(pixie::SaveSceneFile(rig.world, rig.types, root / report["stage"].get<std::string>() / "demo.scene").ok, "cannot save demo scene");
}

void CalculatorStage(const std::filesystem::path& root, Json& report) {
    const auto templates = root / "templates";
    if (!std::filesystem::exists(root / "calculator" / "chip.json")) {
    Emit(root, "calculator", "dependencies_started");
    Require(codec::BuildEvery(templates) && memory::BuildEvery(templates) && calculator::BuildCalculatorTemplates(templates), "calculator dependency construction failed");
    Emit(root, "calculator", "dependencies_built");
    {
        Rig author(false, false, true);
        const auto made = calculator::BuildCalculatorDevice(author, templates);
        Require(made.parts.built && made.device, "calculator construction failed");
        Emit(root, "calculator", "circuit_built");
        // Preserve the actual device face and stateful circuit, without replacing it with a truth table.
        Require(SaveChipDocument(author.world, author.types, made.device, "calculator", root / "calculator" / "chip.json", false).ok, "cannot save calculator chip");
        Emit(root, "calculator", "portable_chip_saved");
    }
    } else {
        report["resumed_portable_document"] = true;
        Emit(root, "calculator", "resumed_portable_document", {{"fingerprint_fnv1a64", Fingerprint(root / "calculator" / "chip.json")}});
    }
    Rig rig(false, false, true);
    const auto loaded = PlaceTemplate(rig.world, rig.types, root / "calculator" / "chip.json", {0, 0});
    Require(loaded.size() == 1, "cannot reload portable calculator");
    calculator::Calculator calc;
    for (const auto e : ContentsOf(rig.world, loaded.front())) {
        if (!e.Has<Piece>()) continue;
        if (e.Get<Inside>().chip != loaded.front().Id()) continue;
        const auto& p = e.Get<Piece>();
        if (p.kind == PieceKind::Pinpad) calc.pinpad = e;
        if (p.kind == PieceKind::Button && p.label == "AC") calc.ac = e;
        if (p.kind == PieceKind::Button && p.label == "compute") calc.compute = e;
        if (p.label == "SUB") calc.sub = e;
        if (p.label == "A") calc.displayA = e;
        if (p.label == "B") calc.displayB = e;
        if (p.label == "=") calc.result = e;
    }
    Require(calc.pinpad && calc.ac && calc.compute && calc.sub && calc.displayA && calc.displayB && calc.result, "portable calculator lost its interface");
    Emit(root, "calculator", "reloaded_in_fresh_world");
    // Runtime PieceState is intentionally absent from files; buttons become operable on the first step.
    rig.Run(1);
    HoldButton(calc.ac, true); rig.Run(2); HoldButton(calc.ac, false);
    Require(Settle(rig, calc.pinpad), "calculator clear did not settle");
    Emit(root, "calculator", "cleared", Snapshot(rig));
    report["cases"] = Json::array();
    for (const int key : {1, 2, 3, kPinpadOk, 4, 5, 6, 7, 8, 9, kPinpadOk}) PressPinpad(calc.pinpad, key);
    Require(Settle(rig, calc.pinpad), "calculator entry did not settle");
    const auto enteredA = calculator::Shown(rig, calc.displayA), enteredB = calculator::Shown(rig, calc.displayB);
    Emit(root, "calculator", "operand_observation", {{"expected_a", 123}, {"actual_a", enteredA}, {"expected_b", 456789}, {"actual_b", enteredB}});
    Require(enteredA == 123 && enteredB == 456789, std::format("calculator operand mismatch: A={}, B={}", enteredA, enteredB));
    Emit(root, "calculator", "operands_entered", Snapshot(rig));
    for (const bool subtract : {false, true}) {
        const auto steps = TelemetryOf(rig.world).steps;
        const auto cpu = TelemetryOf(rig.world).simulation.totalMs;
        calc.sub.Get<Piece>().on = subtract; MarkPieceDirty(calc.sub);
        HoldButton(calc.compute, true); rig.Run(2); HoldButton(calc.compute, false);
        const bool settled = Settle(rig, calc.pinpad);
        const auto actual = calculator::ShownSigned(rig, calc.result), expected = subtract ? -456666ll : 456912ll;
        report["cases"].push_back({{"operation", subtract ? "subtract" : "add"}, {"a", 123}, {"b", 456789},
            {"expected", expected}, {"actual", actual}, {"settled", settled}, {"steps", TelemetryOf(rig.world).steps - steps},
            {"simulation_cpu_ms", TelemetryOf(rig.world).simulation.totalMs - cpu}});
        Require(settled && actual == expected, "calculator result mismatch");
        Emit(root, "calculator", "operation_verified", report["cases"].back());
    }
    report["telemetry"] = Snapshot(rig);
    Require(pixie::SaveSceneFile(rig.world, rig.types, root / "calculator" / "demo.scene").ok, "cannot save calculator scene");
}

void ExportProgression(const std::filesystem::path& root) {
    const auto destination = root / "exports";
    Require(!std::filesystem::exists(destination), "exports already exist; preserve them");
    // Check every receipt before creating export files.
    for (const auto stage : {"adder-4", "adder-8", "adder-16", "adder-32", "calculator"}) {
        std::ifstream input(root / stage / "report.json"); Json report; input >> report;
        Require(report.value("status", "") == "passed" && Fingerprint(root / stage / "chip.json") == report.value("chip_fingerprint_fnv1a64", ""), "export checkpoint verification failed");
    }
    std::filesystem::create_directories(destination / "bundles");
    for (const std::string stage : {"adder-4", "adder-8", "adder-16", "adder-32", "calculator"}) {
        std::ifstream file(root / stage / "chip.json"); Json package; file >> package;
        const std::string oldName = package["root"], name = "progression " + std::string(package["meta"]["displayName"]);
        Json circuit = package["circuits"][oldName];
        circuit["meta"]["name"] = name; circuit["meta"]["displayName"] = name;
        package["circuits"].erase(oldName); package["circuits"][name] = std::move(circuit);
        package["root"] = name; package["meta"] = package["circuits"][name]["meta"];
        Write(destination / "bundles" / ("progression-" + stage + ".json"), package);
        if (stage != "calculator") {
            Rig demo;
            Require(pixie::LoadSceneFile(demo.world, demo.types, root / stage / "demo.scene").ok, "cannot load demo export source");
            const auto result = SaveToLibrary(demo.world, demo.types, {}, name + " demo", destination);
            Require(result.ok, result.message);
        }
    }
    Json manifest = Json::array();
    for (const auto& file : std::filesystem::directory_iterator(destination / "bundles"))
        if (file.path().extension() == ".json") manifest.push_back({{"file", file.path().filename().string()}, {"fingerprint_fnv1a64", Fingerprint(file.path())}});
    Write(destination / "manifest.json", manifest);
}

void VerifyExports(const std::filesystem::path& root) {
    const auto folder = root / "exports";
    std::ifstream input(folder / "manifest.json"); Json manifest; input >> manifest;
    Json verification = Json::array();
    for (const auto& entry : manifest) {
        const auto file = folder / "bundles" / entry["file"].get<std::string>();
        Require(Fingerprint(file) == entry["fingerprint_fnv1a64"].get<std::string>(), "export changed after manifest");
        std::ifstream source(file); Json document; source >> document;
        const auto& meta = document["meta"];
        const std::string name = meta["name"];
        Rig rig;
        if (meta.value("chipDocument", false)) {
            const auto loaded = PlaceTemplate(rig.world, rig.types, file, {0, 0});
            Require(loaded.size() == 1 && loaded[0].Get<Chip>().name == name, "exported chip cannot be instantiated");
        } else {
            SaveInfo save; save.path = file; save.name = name; save.bundle = true; save.whole = true;
            std::vector<pixie::Entity> added;
            Require(LoadFromLibrary(rig.world, rig.types, save, {0, 0}, added).ok, "exported demo cannot be opened");
            Require(Settle(rig), "exported demo did not settle");
            std::uint64_t value = 0;
            rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
                if (!e.Has<Inside>() && p.kind == PieceKind::Out && p.label.starts_with("S"))
                    value |= OutputOf(e) ? std::uint64_t{1} << std::stoi(p.label.substr(1)) : 0;
            });
            Require(value == (name == "progression adder 4 demo" ? 15u : 155u), "exported demo result mismatch");
        }
        auto snapshot = Snapshot(rig);
        snapshot["file"] = file.filename().string(); snapshot["name"] = name; snapshot["status"] = "passed";
        verification.push_back(std::move(snapshot));
    }
    Require(verification.size() == 9, "expected five chips and four demos");
    Write(folder / "verification.json", verification);
}
}

int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "Usage: logic-progress <output-root> <adder-4|adder-8|adder-16|adder-32|calculator|export>\n"; return 2; }
    const auto root = std::filesystem::absolute(argv[1]);
    const std::string stage = argv[2];
    if (stage == "export" || stage == "verify-export") {
        try {
            if (stage == "export") ExportProgression(root); else VerifyExports(root);
            std::cout << stage << " completed\n"; return 0;
        }
        catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (stage != "adder-4" && stage != "adder-8" && stage != "adder-16" && stage != "adder-32" && stage != "calculator") return 2;
    Json report = {{"schema", "logic-progression/1"}, {"stage", stage}, {"status", "running"},
        {"assembly", "existing real-component builders; no manual placement claim"}, {"headless", true}};
    const auto start = Clock::now();
    try {
        Require(!std::filesystem::exists(root / stage / "report.json"), "stage already has a receipt; preserve it and use a fresh output root for a repeat");
        std::filesystem::create_directories(root / stage);
        std::filesystem::create_directories(root / "templates");
        const auto userData = (root / "user-data").string();
#ifdef _WIN32
        _putenv_s("PIXIE_USER_DATA", userData.c_str());
#else
        setenv("PIXIE_USER_DATA", userData.c_str(), 1);
#endif
        if (stage == "adder-4") Require(adder::BuildHalf(root / "templates") && adder::BuildFull(root / "templates"), "cannot build half/full adder dependencies");
        else {
            const auto previous = stage == "adder-8" ? "adder-4" : stage == "adder-16" ? "adder-8" : stage == "adder-32" ? "adder-16" : "adder-32";
            std::ifstream input(root / previous / "report.json"); Json receipt; input >> receipt;
            Require(receipt.value("status", "") == "passed", "previous chip has no successful checkpoint");
            const auto fingerprint = Fingerprint(root / previous / "chip.json");
            Require(fingerprint == receipt.value("chip_fingerprint_fnv1a64", ""), "previous checkpoint artifact changed");
            const std::string previousName = previous == std::string("adder-4") ? "adder 4" : previous == std::string("adder-8") ? "adder 8" : previous == std::string("adder-16") ? "adder 16" : "adder 32";
            Require(Fingerprint(root / "templates" / (previousName + ".json")) == fingerprint, "dependency template differs from its checkpoint");
            report["dependency_fingerprint_fnv1a64"] = fingerprint;
        }
        if (stage == "calculator") CalculatorStage(root, report);
        else AdderStage(root, std::stoi(stage.substr(6)), report);
        report["chip_fingerprint_fnv1a64"] = Fingerprint(root / stage / "chip.json");
        report["status"] = "passed";
        Emit(root, stage, "checkpoint_passed");
    } catch (const std::exception& error) { report["status"] = "failed"; report["error"] = error.what(); }
    report["wall_seconds"] = std::chrono::duration<double>(Clock::now() - start).count();
    // Never replace an existing receipt, including after a refused repeat.
    if (!std::filesystem::exists(root / stage / "report.json")) Write(root / stage / "report.json", report);
    std::cout << report.dump(2) << '\n';
    return report["status"] == "passed" ? 0 : 1;
}
