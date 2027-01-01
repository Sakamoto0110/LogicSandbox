#include "Adder.hpp"
#include "CalculatorDemo.hpp"
#include "Check.hpp"
#include "Codec.hpp"
#include "Devices.hpp"
#include "Library.hpp"
#include "Memory.hpp"
#include "Rig.hpp"

#include "pixie/runtime/Scene.hpp"

#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <crtdbg.h>
#include <process.h>
#else
#include <unistd.h>
#endif
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Points PIXIE_USER_DATA at an empty folder of this run's own, so the player's saves are untouched and
// two runs at once (Debug and Release) do not clear each other's.
void UseTestUserData() {
#ifdef _WIN32
    const int id = _getpid();
#else
    const int id = getpid();
#endif
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("logic-tests-user-data-" + std::to_string(id));
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder, error);
    const std::string value = folder.string();
#ifdef _WIN32
    _putenv_s("PIXIE_USER_DATA", value.c_str());
#else
    setenv("PIXIE_USER_DATA", value.c_str(), 1);
#endif
}

} // namespace

// logic-tests runs every test; logic-tests --write-scene <file> builds the demo circuit with the
// same gestures the tests use, plays it until the lamp is lit, and saves it as a scene, which is
// how the project's scenes/main.scene is made. logic-tests --write-adder <scene> <folder> builds the
// half adder, full adder, and 8-bit adder templates into the player's templates folder, copies them
// to <folder>, and saves the 8-bit adder's demo, settled, as <scene>: how scenes/adder8.scene and
// examples/templates/ are made.
// Saves the circuit in `rig` whole as `name` in the player's saves, and copies its files to `copy`.
bool SaveDemo(Rig& rig, std::string_view name, const std::filesystem::path& copy) {
    const std::filesystem::path saves = SavesFolder("LogicSandbox");
    const SaveReport report = SaveToLibrary(rig.world, rig.types, {}, name, saves);
    std::printf("%s\n", report.message.c_str());
    if (!report.ok) {
        return false;
    }
    std::error_code error;
    for (const char* folder : {"templates", "chips", "devices", "circuits", "bundles"}) {
        std::filesystem::create_directories(copy / folder, error);
        std::filesystem::copy(saves / folder, copy / folder,
                              std::filesystem::copy_options::overwrite_existing | std::filesystem::copy_options::recursive, error);
    }
    return true;
}

// Builds every template the calculator needs in `templates`, then the calculator in `rig` as a device,
// types 123 OK 456789 OK on its pinpad, and computes 123 - 456789 = -456666 (SUB on); false, said on
// stderr, when a template is missing or the numbers or the result do not show.
bool TypeOnCalculator(Rig& rig, const std::filesystem::path& templates) {
    if (!adder::BuildEvery(templates) || !codec::BuildEvery(templates) || !memory::BuildEvery(templates) ||
        !calculator::BuildCalculatorTemplates(templates)) {
        std::fprintf(stderr, "the calculator's templates could not be built\n");
        return false;
    }
    const calculator::CalculatorDevice made = calculator::BuildCalculatorDevice(rig, templates);
    const calculator::Calculator& calc = made.parts;
    if (!calc.built || !made.device) {
        std::fprintf(stderr, "the calculator could not be built\n");
        return false;
    }
    // AC first: the memories start holding whatever they settled in, and AC clears them all.
    HoldButton(calc.ac, true);
    rig.Run(2);
    HoldButton(calc.ac, false);
    for (const int key : {1, 2, 3, kPinpadOk, 4, 5, 6, 7, 8, 9, kPinpadOk}) {
        PressPinpad(calc.pinpad, key);
    }
    const bool settled = calculator::Settle(rig, calc.pinpad);
    if (!settled || calculator::Shown(rig, calc.displayA) != 123 || calculator::Shown(rig, calc.displayB) != 456789) {
        std::fprintf(stderr, "the calculator does not show 123 and 456789 (settled: %d; A %lld, B %lld)\n", settled ? 1 : 0,
                     static_cast<long long>(calculator::Shown(rig, calc.displayA)),
                     static_cast<long long>(calculator::Shown(rig, calc.displayB)));
        return false;
    }
    calc.sub.Get<Piece>().on = true;
    adder::Mark(calc.sub);
    HoldButton(calc.compute, true);
    rig.Run(2);
    HoldButton(calc.compute, false);
    if (!calculator::Settle(rig, calc.pinpad) || calculator::ShownSigned(rig, calc.result) != -456666) {
        std::uint64_t a = 0;
        std::uint64_t b = 0;
        for (std::size_t i = 0; i < 32; ++i) {
            a |= OutputOf(calc.lightsA[i]) ? std::uint64_t{1} << i : 0;
            b |= OutputOf(calc.lightsB[i]) ? std::uint64_t{1} << i : 0;
        }
        std::fprintf(stderr, "the calculator does not show -456666 (it shows %lld; A %lld = %llu, B %lld = %llu)\n",
                     static_cast<long long>(calculator::ShownSigned(rig, calc.result)), static_cast<long long>(calculator::Shown(rig, calc.displayA)),
                     static_cast<unsigned long long>(a), static_cast<long long>(calculator::Shown(rig, calc.displayB)),
                     static_cast<unsigned long long>(b));
        return false;
    }
    return true;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    // A failed assertion of the debug runtime is written to stderr and ends the run, instead of a
    // dialog that waits for someone at the computer.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    // logic-tests --write-saves <saves folder> <templates folder>: stage 1's lamp, the devices, the
    // keypad into the display through the encoder and the decoder, the memories, the bus, the pinpad
    // typing onto a numeric display, the calculator keeping 123 and 456789, and the 4-, 8-, 16-, and
    // 32-bit adders' demos, each saved whole with the circuits inside in the player's saves and copied
    // to <saves folder> (examples/saves); every adder, codec, memory, and calculator template is made
    // in the player's templates folder and copied to <templates folder> (examples/templates).
    if (argc == 4 && std::string_view(argv[1]) == "--write-saves") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !adder::BuildEvery(templates) || !codec::BuildEvery(templates) || !memory::BuildEvery(templates) ||
            !calculator::BuildCalculatorTemplates(templates)) {
            std::fprintf(stderr, "the adders', the codec's, the memories', or the calculator's templates could not be built\n");
            return 1;
        }
        std::error_code error;
        std::filesystem::create_directories(argv[3], error);
        // Both libraries on their shelves first, an older one's parts moved out of circuits/, so the
        // copies below land on files of their own.
        ListSaves(SavesFolder("LogicSandbox"));
        ListSaves(argv[2]);
        // The adders', the codec's, and the memories' templates only: the player's own templates stay
        // theirs.
        std::vector<std::string_view> names = {adder::kHalf, adder::kFull, adder::kFour, adder::kEight, adder::kSixteen, adder::kThirtyTwo};
        names.insert(names.end(), codec::kNames.begin(), codec::kNames.end());
        names.insert(names.end(), memory::kNames.begin(), memory::kNames.end());
        names.insert(names.end(), calculator::kNames.begin(), calculator::kNames.end());
        names.insert(names.end(), calculator::kResultNames.begin(), calculator::kResultNames.end());
        names.push_back(calculator::kControl);
        for (const std::string_view name : names) {
            // "binary to bcd 32" is some 70 MB as a template, every chip in it written out whole: the
            // repository keeps it only as a circuit of the library, in examples/saves/circuits.
            if (name == calculator::kDabble) {
                continue;
            }
            const std::string file = std::string(name) + ".json";
            std::filesystem::copy_file(templates / file, std::filesystem::path(argv[3]) / file,
                                       std::filesystem::copy_options::overwrite_existing, error);
        }
        Rig lamp;
        BuildDemo(lamp);
        if (!SaveDemo(lamp, "lamp demo", argv[2])) {
            return 1;
        }
        Rig devicesRig;
        devices::BuildDemo(devicesRig);
        devicesRig.Run(240);
        if (!SaveDemo(devicesRig, "devices demo", argv[2])) {
            return 1;
        }
        Rig keys;
        const codec::Demo codecDemo = codec::BuildDemo(keys, templates, 5);
        adder::Settle(keys, [] { return 0; });
        if (codec::Segments(keys, codecDemo) != codec::kSegments[5]) {
            std::fprintf(stderr, "the keypad's 5 does not show 5\n");
            return 1;
        }
        if (!SaveDemo(keys, "keypad to display demo", argv[2])) {
            return 1;
        }
        Rig memories;
        memory::BuildDemo(memories, templates);
        adder::Settle(memories, [] { return 0; });
        if (!SaveDemo(memories, "memory demo", argv[2])) {
            return 1;
        }
        Rig buses;
        devices::BuildBusDemo(buses);
        adder::Settle(buses, [] { return 0; });
        if (!SaveDemo(buses, "bus demo", argv[2])) {
            return 1;
        }
        Rig typing;
        calculator::BuildDemo(typing, templates);
        adder::Settle(typing, [] { return 0; });
        if (!SaveDemo(typing, "pinpad demo", argv[2])) {
            return 1;
        }
        Rig calculating;
        if (!TypeOnCalculator(calculating, templates) || !SaveDemo(calculating, "calculator demo", argv[2])) {
            return 1;
        }
        struct Adder {
            std::string_view name;
            std::uint64_t a;
            std::uint64_t b;
        };
        for (const Adder& each : {Adder{adder::kFour, 9, 6}, Adder{adder::kEight, 100, 55}, Adder{adder::kSixteen, 40000, 25000},
                                  Adder{adder::kThirtyTwo, 3000000000, 1000000000}}) {
            Rig rig;
            adder::Demo demo = adder::BuildDemoOf(rig, templates, each.name, each.a, each.b);
            adder::Settle(rig, [] { return 0; }, 100000);
            if (adder::ReadWide(demo) != each.a + each.b) {
                std::fprintf(stderr, "%s adds %llu + %llu to %llu\n", std::string(each.name).c_str(),
                             static_cast<unsigned long long>(each.a), static_cast<unsigned long long>(each.b),
                             static_cast<unsigned long long>(adder::ReadWide(demo)));
                return 1;
            }
            if (!SaveDemo(rig, std::string(each.name) + " demo", argv[2])) {
                return 1;
            }
        }
        return 0;
    }
    // logic-tests --write-codec <file>: the keypad-to-display demo (5 pressed), settled, as a scene, to
    // look at it; its templates are made in the player's templates folder.
    if (argc == 3 && std::string_view(argv[1]) == "--write-codec") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !codec::BuildEvery(templates)) {
            return 1;
        }
        Rig rig;
        codec::BuildDemo(rig, templates, 5);
        adder::Settle(rig, [] { return 0; });
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    // logic-tests --write-memory <file>: the memories' demo, settled, as a scene, to look at it; its
    // templates are made in the player's templates folder.
    if (argc == 3 && std::string_view(argv[1]) == "--write-memory") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !codec::BuildEvery(templates) || !memory::BuildEvery(templates)) {
            return 1;
        }
        Rig rig;
        memory::BuildDemo(rig, templates);
        adder::Settle(rig, [] { return 0; });
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    // logic-tests --write-pinpad <file>: the pinpad demo, 123 typed, as a scene, to look at it; its
    // templates are made in the player's templates folder.
    if (argc == 3 && std::string_view(argv[1]) == "--write-pinpad") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !adder::BuildEvery(templates) || !codec::BuildEvery(templates) || !memory::BuildEvery(templates) || !calculator::BuildEvery(templates)) {
            return 1;
        }
        Rig rig;
        const calculator::Demo demo = calculator::BuildDemo(rig, templates);
        for (const int key : {kPinpadClear, 1, 2, 3}) {
            PressPinpad(demo.pinpad, key);
        }
        calculator::Settle(rig, demo.pinpad);
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    // logic-tests --write-calculator <file>: the calculator, 123 - 456789 computed, as a scene, to
    // look at it; its templates are made in the player's templates folder.
    if (argc == 3 && std::string_view(argv[1]) == "--write-calculator") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        Rig rig;
        if (templates.empty() || !TypeOnCalculator(rig, templates)) {
            return 1;
        }
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    // logic-tests --write-bus <file>: the bus demo as a scene, to look at it.
    if (argc == 3 && std::string_view(argv[1]) == "--write-bus") {
        Rig rig;
        devices::BuildBusDemo(rig);
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    // logic-tests --write-devices <file>: the devices' demo as a scene, to look at it.
    if (argc == 3 && std::string_view(argv[1]) == "--write-devices") {
        Rig rig;
        devices::BuildDemo(rig);
        return pixie::SaveSceneFile(rig.world, rig.types, argv[2]).ok ? 0 : 1;
    }
    if (argc == 4 && std::string_view(argv[1]) == "--write-adder") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !adder::BuildAll(templates)) {
            std::fprintf(stderr, "the adder's templates could not be built\n");
            return 1;
        }
        std::error_code error;
        std::filesystem::create_directories(argv[3], error);
        for (const std::string_view name : {adder::kHalf, adder::kFull, adder::kEight}) {
            const std::string file = std::string(name) + ".json";
            std::filesystem::copy_file(templates / file, std::filesystem::path(argv[3]) / file,
                                       std::filesystem::copy_options::overwrite_existing, error);
        }
        Rig rig;
        adder::Demo demo = adder::BuildDemo8(rig, templates);
        const int sum = adder::Settle(rig, [&] { return adder::Read(demo); });
        if (sum != 155) {
            std::fprintf(stderr, "the demo adds 100 + 55 to %d\n", sum);
            return 1;
        }
        const pixie::SceneReport report = pixie::SaveSceneFile(rig.world, rig.types, argv[2]);
        if (!report.ok) {
            std::fprintf(stderr, "%s\n", report.error.c_str());
            return 1;
        }
        std::printf("wrote %s and the templates in %s and %s\n", argv[2], templates.string().c_str(), argv[3]);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--write-scene") {
        Rig rig;
        const pixie::Entity lamp = BuildDemo(rig);
        rig.Run(240);
        if (!rig.Lit(lamp)) {
            std::fprintf(stderr, "the demo's lamp did not light\n");
            return 1;
        }
        const pixie::SceneReport report = pixie::SaveSceneFile(rig.world, rig.types, argv[2]);
        if (!report.ok) {
            std::fprintf(stderr, "%s\n", report.error.c_str());
            return 1;
        }
        std::printf("wrote %s\n", argv[2]);
        return 0;
    }
    UseTestUserData();
    // logic-tests --only <text>: the tests whose name holds <text>.
    return check::RunAll(argc == 3 && std::string_view(argv[1]) == "--only" ? std::string_view(argv[2]) : std::string_view());
}
