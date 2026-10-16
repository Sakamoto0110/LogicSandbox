#include "Check.hpp"
#include "Rig.hpp"

#include "Saves.hpp"

#include "pixie/runtime/Scene.hpp"
#include "pixie/runtime/Transform2D.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

std::uint64_t IdOf(pixie::World& world, entt::entity entity) {
    return world.Registry().valid(entity) ? world.Wrap(entity).Get<pixie::SceneId>().value : 0;
}

// What a circuit is, by scene ID, in an order that does not depend on the World's.
struct Snapshot {
    std::vector<std::tuple<std::uint64_t, int, int, bool, double, double, double, double>> pieces;
    std::vector<std::tuple<std::uint64_t, std::uint64_t, int, std::vector<std::pair<double, double>>>> wires;
    bool operator==(const Snapshot&) const = default;
};

Snapshot Take(pixie::World& world) {
    Snapshot s;
    world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity e, const Piece& p, const pixie::Transform2D& t) {
        s.pieces.emplace_back(IdOf(world, e.Id()), static_cast<int>(p.kind), p.inputs, p.on, t.position.x, t.position.y,
                              t.rotation, t.scale.x);
    });
    world.Each<const Wire>([&](pixie::Entity, const Wire& w) {
        std::vector<std::pair<double, double>> bends;
        for (const pxPoint b : w.bends) {
            bends.emplace_back(b.x, b.y);
        }
        s.wires.emplace_back(IdOf(world, w.from), IdOf(world, w.to), w.toPin, bends);
    });
    std::sort(s.pieces.begin(), s.pieces.end());
    std::sort(s.wires.begin(), s.wires.end());
    return s;
}

pixie::Entity Find(Rig& rig, PieceKind kind, int nth = 0) {
    std::vector<pixie::Entity> found;
    rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
        if (p.kind == kind) {
            found.push_back(e);
        }
    });
    std::sort(found.begin(), found.end(), [&](pixie::Entity a, pixie::Entity b) { return IdOf(rig.world, a.Id()) < IdOf(rig.world, b.Id()); });
    return nth < static_cast<int>(found.size()) ? found[static_cast<std::size_t>(nth)] : pixie::Entity{};
}

std::filesystem::path SavePath() {
    return CircuitPath("LogicSandbox");
}

// No save, as before the player's first Ctrl + S.
void Forget() {
    std::error_code error;
    std::filesystem::remove(SavePath(), error);
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

} // namespace

// Ctrl + S saves the circuit; after changes, Ctrl + O brings back the same pieces and wires, with
// their scene IDs, and once the signals have run again, the same outputs.
TEST(ASavedCircuitLoadsAsItWas) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    rig.Run(240);
    CHECK(rig.Lit(Find(rig, PieceKind::Lamp)));
    const Snapshot saved = Take(rig.world);

    rig.PressWithControl(pixie::Key::S);
    CHECK(rig.Game().Message() == "Circuit saved." && std::filesystem::is_regular_file(SavePath()));

    // Changes: the gate removed, a wire's bend gone, a new gate, and a wire being drawn.
    RemovePiece(rig.world, Find(rig, PieceKind::And));
    rig.Place(PieceKind::Xor, pxPoint(0.0, 200.0));
    rig.Click(rig.OutputEnd(Find(rig, PieceKind::Power)));
    CHECK(rig.Game().IsWiring() && !(Take(rig.world) == saved));

    rig.PressWithControl(pixie::Key::O);
    CHECK(rig.Game().Message() == "Circuit loaded.");
    CHECK(Take(rig.world) == saved);
    CHECK(!rig.Game().IsWiring() && rig.Game().Selection(rig.world).empty() && rig.Game().SelectedWires(rig.world).empty());

    // Signals start dark and run again: the lamp lights again.
    const pixie::Entity lamp = Find(rig, PieceKind::Lamp);
    CHECK(!rig.Lit(lamp));
    rig.Run(240);
    CHECK(rig.Lit(lamp));
}

// A source saved off comes back off, and its lamp stays dark.
TEST(ASourceSavedOffComesBackOff) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    const pixie::Entity source = Find(rig, PieceKind::Power);
    const std::uint64_t id = IdOf(rig.world, source.Id());
    rig.Click(rig.Screen(source.Get<pixie::Transform2D>().position));
    CHECK(!source.Get<Piece>().on);
    rig.PressWithControl(pixie::Key::S);

    rig.Click(rig.Screen(source.Get<pixie::Transform2D>().position));
    CHECK(source.Get<Piece>().on);
    rig.PressWithControl(pixie::Key::O);
    const pixie::Entity loaded = Find(rig, PieceKind::Power);
    CHECK(IdOf(rig.world, loaded.Id()) == id && !loaded.Get<Piece>().on);
    rig.Run(240);
    CHECK(!rig.Lit(Find(rig, PieceKind::Lamp)));
}

// Ctrl + O without a save, or with a file that is not a circuit, changes nothing and says why.
TEST(LoadingNothingOrSomethingElseChangesNothing) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    const Snapshot before = Take(rig.world);

    rig.PressWithControl(pixie::Key::O);
    CHECK(rig.Game().Message().starts_with("No saved circuit yet"));
    CHECK(Take(rig.world) == before);

    {
        std::ofstream broken(SavePath(), std::ios::binary);
        broken << "not a circuit";
    }
    rig.PressWithControl(pixie::Key::O);
    CHECK(rig.Game().Message().starts_with("Could not load the circuit"));
    CHECK(Take(rig.world) == before);

    // A set of entities that is not a circuit, as a template will be.
    const pixie::Entity gate = Find(rig, PieceKind::And);
    pixie::SaveTextFile(pixie::WriteEntities(rig.world, rig.types, std::span(&gate, 1), R"({"kind": "template"})"), SavePath());
    rig.PressWithControl(pixie::Key::O);
    CHECK(rig.Game().Message() == "Could not load the circuit: the file holds something else.");
    CHECK(Take(rig.world) == before);
}

// The save's meta names it a circuit and counts its pieces and wires.
TEST(TheSaveSaysWhatItHolds) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    rig.PressWithControl(pixie::Key::S);
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(ReadAll(SavePath()));
    CHECK(meta.ok && meta.entityCount == 7);
    CHECK(meta.meta.find(R"("kind":"circuit")") != std::string::npos);
    CHECK(meta.meta.find(R"("pieces":4)") != std::string::npos && meta.meta.find(R"("wires":3)") != std::string::npos);
}
