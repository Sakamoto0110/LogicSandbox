#include "Check.hpp"
#include "Rig.hpp"

#include "Library.hpp"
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

// What a circuit is, by the places of its pieces, in an order that does not depend on the World's: a
// load makes new entities, with new scene IDs.
struct Snapshot {
    std::vector<std::tuple<double, double, int, int, bool, double, double>> pieces;
    std::vector<std::tuple<double, double, double, double, int, std::vector<std::pair<double, double>>>> wires;
    bool operator==(const Snapshot&) const = default;
};

Snapshot Take(pixie::World& world) {
    Snapshot s;
    world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity, const Piece& p, const pixie::Transform2D& t) {
        s.pieces.emplace_back(t.position.x, t.position.y, static_cast<int>(p.kind), p.inputs, p.on, t.rotation, t.scale.x);
    });
    const auto at = [&](entt::entity e) {
        return world.Registry().valid(e) ? world.Wrap(e).Get<pixie::Transform2D>().position : pxPoint(0.0, 0.0);
    };
    world.Each<const Wire>([&](pixie::Entity, const Wire& w) {
        std::vector<std::pair<double, double>> bends;
        for (const pxPoint b : w.bends) {
            bends.emplace_back(b.x, b.y);
        }
        s.wires.emplace_back(at(w.from).x, at(w.from).y, at(w.to).x, at(w.to).y, w.toPin, bends);
    });
    std::sort(s.pieces.begin(), s.pieces.end());
    std::sort(s.wires.begin(), s.wires.end());
    return s;
}

pixie::Entity Find(Rig& rig, PieceKind kind) {
    pixie::Entity found;
    double y = 1e300;
    rig.world.Each<const Piece, const pixie::Transform2D>([&](pixie::Entity e, const Piece& p, const pixie::Transform2D& t) {
        if (p.kind == kind && t.position.y < y) {
            found = e;
            y = t.position.y;
        }
    });
    return found;
}

std::filesystem::path Saves() {
    return SavesFolder("LogicSandbox");
}

// No saves, as before the player's first Ctrl + S.
void Forget() {
    std::error_code error;
    std::filesystem::remove_all(Saves(), error);
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// Ctrl + S, the name typed, and Enter.
void SaveAs(Rig& rig, std::string_view name) {
    rig.PressWithControl(pixie::Key::S);
    for (const char c : name) {
        rig.Press(static_cast<pixie::Key>(c - 'a' + static_cast<int>(pixie::Key::A)));
    }
    rig.Press(pixie::Key::Enter);
}

// Ctrl + O and a click on the library's save named `name`; false when the menu does not offer it.
bool LoadByMenu(Rig& rig, std::string_view name) {
    rig.PressWithControl(pixie::Key::O);
    const std::vector<SaveInfo> saves = rig.Game().Saves();
    for (std::size_t i = 0; i < saves.size(); ++i) {
        if (saves[i].name == name && !saves[i].bundle) {
            const pxRect r = Sandbox::MenuRowRect(static_cast<int>(i));
            rig.Click(pxPoint(r.x + 8.0, r.y + 8.0));
            return true;
        }
    }
    rig.Press(pixie::Key::Escape);
    return false;
}

} // namespace

// Ctrl + S saves the whole circuit under a typed name; after changes, loading it from the menu brings
// back the same pieces and wires in their places, and once the signals have run again, the same
// outputs.
TEST(ASavedCircuitLoadsAsItWas) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    rig.Press(pixie::Key::Escape);
    rig.Run(240);
    CHECK(rig.Lit(Find(rig, PieceKind::Lamp)));
    const Snapshot saved = Take(rig.world);

    SaveAs(rig, "demo");
    CHECK(rig.Game().Message().starts_with("Saved \"demo\"") && std::filesystem::is_regular_file(Saves() / "circuits" / "demo.json"));

    // Changes: the gate removed, a new gate, and a wire being drawn.
    RemovePiece(rig.world, Find(rig, PieceKind::And));
    rig.Place(PieceKind::Xor, pxPoint(0.0, 200.0));
    rig.Click(rig.OutputEnd(Find(rig, PieceKind::Power)));
    CHECK(rig.Game().IsWiring() && !(Take(rig.world) == saved));

    CHECK(LoadByMenu(rig, "demo"));
    CHECK(rig.Game().Message() == "Loaded \"demo\".");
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
    const pxPoint place = source.Get<pixie::Transform2D>().position;
    rig.Click(rig.Screen(place));
    CHECK(!source.Get<Piece>().on);
    rig.Press(pixie::Key::Escape);
    SaveAs(rig, "off");

    rig.Click(rig.Screen(place));
    CHECK(source.Get<Piece>().on);
    CHECK(LoadByMenu(rig, "off"));
    const pixie::Entity loaded = Find(rig, PieceKind::Power);
    CHECK(loaded.Get<pixie::Transform2D>().position == place && !loaded.Get<Piece>().on);
    rig.Run(240);
    CHECK(!rig.Lit(Find(rig, PieceKind::Lamp)));
}

// The menu offers nothing before the first save, and never a file that is not a circuit; choosing
// nothing changes nothing.
TEST(LoadingNothingOrSomethingElseChangesNothing) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    const Snapshot before = Take(rig.world);
    CHECK(!LoadByMenu(rig, "demo") && rig.Game().Saves().empty());
    CHECK(Take(rig.world) == before);

    std::filesystem::create_directories(Saves() / "circuits");
    {
        std::ofstream broken(Saves() / "circuits" / "broken.json", std::ios::binary);
        broken << "not a circuit";
    }
    // A set of entities that is not a circuit, as a template is.
    const pixie::Entity gate = Find(rig, PieceKind::And);
    pixie::SaveTextFile(pixie::WriteEntities(rig.world, rig.types, std::span(&gate, 1), R"({"kind": "template"})"),
                        Saves() / "circuits" / "template.json");
    CHECK(!LoadByMenu(rig, "broken") && !LoadByMenu(rig, "template") && rig.Game().Saves().empty());
    CHECK(Take(rig.world) == before);
}

// The save's meta names it a circuit, whole, and counts its pieces and wires.
TEST(TheSaveSaysWhatItHolds) {
    Forget();
    Rig rig;
    BuildDemo(rig);
    rig.Press(pixie::Key::Escape);
    SaveAs(rig, "demo");
    const pixie::FragmentMeta meta = pixie::ReadFragmentMeta(ReadAll(Saves() / "circuits" / "demo.json"));
    CHECK(meta.ok && meta.entityCount == 7);
    CHECK(meta.meta.find(R"("kind":"circuit")") != std::string::npos && meta.meta.find(R"("whole":true)") != std::string::npos);
    CHECK(meta.meta.find(R"("pieces":4)") != std::string::npos && meta.meta.find(R"("wires":3)") != std::string::npos);
}
