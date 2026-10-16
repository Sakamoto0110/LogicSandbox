#include "Check.hpp"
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
// how the project's scenes/main.scene is made.
int main(int argc, char** argv) {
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
