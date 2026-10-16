#include "Adder.hpp"
#include "Check.hpp"
#include "Library.hpp"
#include "Rig.hpp"

#include "pixie/runtime/Scene.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

// Points PIXIE_USER_DATA at an empty folder of the tests' own, so the player's saves are untouched.
void UseTestUserData() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "logic-tests-user-data";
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
    for (const char* folder : {"circuits", "bundles"}) {
        std::filesystem::create_directories(copy / folder, error);
        std::filesystem::copy(saves / folder, copy / folder,
                              std::filesystem::copy_options::overwrite_existing | std::filesystem::copy_options::recursive, error);
    }
    return true;
}

int main(int argc, char** argv) {
    // logic-tests --write-saves <folder>: stage 1's lamp and the 8-bit adder's demo, each saved whole,
    // with the circuits inside, in the player's saves, and copied to <folder> (examples/saves).
    if (argc == 3 && std::string_view(argv[1]) == "--write-saves") {
        const std::filesystem::path templates = TemplatesFolder("LogicSandbox");
        if (templates.empty() || !adder::BuildAll(templates)) {
            std::fprintf(stderr, "the adder's templates could not be built\n");
            return 1;
        }
        Rig lamp;
        BuildDemo(lamp);
        Rig eight;
        adder::Demo demo = adder::BuildDemo8(eight, templates);
        if (adder::Settle(eight, [&] { return adder::Read(demo); }) != 155) {
            std::fprintf(stderr, "the demo does not add 100 + 55\n");
            return 1;
        }
        return SaveDemo(lamp, "lamp demo", argv[2]) && SaveDemo(eight, "adder 8 demo", argv[2]) ? 0 : 1;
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
    return check::RunAll();
}
