// logic-shot: a picture of the project as the player draws it, at a zoom and a center given on the
// command line, without anyone at the computer: the session plays for a while, then one frame is
// rendered into a hidden window's render target and saved as a PNG.
//
//   logic-shot <project folder> <out.png> [--zoom <z>] [--center <x>,<y>] [--seconds <s>]
//              [--size <width>x<height>] [--frames <n>] [--pinpad <keys>] [--wires on|off]
//              [--inside <chip>/<chip>/...] [--reveal <chip>/<chip>/...] [--hover <x>,<y>]
//              [--reopen-last on|off] [--example <circuit name>] [--pulses <count>] [--program on|off]
//              [--irq-at <pulse number>] raises IRQ0 on that edge of an example or saved 8-bit board
//              [--catalog basic|intermediate|advanced|examples] [--search <text>] [--paused on|off]
// Use PIXIE_USER_DATA with a private save snapshot when reopening for benchmarks.
//
// With --hover, the cursor rests on that point of the World, in world units, for the picture: what the
// game shows under it shows (a junction's wires and tooltip, a slot's name).
//
// With --pinpad, the first pinpad in the scene is pressed each key of <keys> in turn: a digit, C, or
// K for OK; A presses the button labelled AC and = the one labelled compute, - switches the In port
// or the power source labelled SUB on and + off, each once what came before it has been sent and nothing is left to
// happen in the circuit.
//
// With --wires off, the wires are hidden, as the panel's checkbox hides them.
//
// With --inside, the picture is taken in the inside view, as the gears go in: the first chip at the
// top named the first name, then the first chip in it named the next, and so on, framed as the game
// frames it unless --zoom or --center say otherwise.
//
// With --reveal, the chips named are revealed in place, as their gears would: the first chip at the
// top named the first name, then the first chip in it named the next, and so on; several such paths
// apart by commas.
//
// With --frames, it also times n frames at that zoom, the steps and the drawing apart, and prints
// the average of each.

#include "pixie/platform/Window.hpp"
#include "pixie/render/RenderTarget.hpp"
#include "pixie/render/Screenshot.hpp"
#include "pixie/render/gl/GlLoader.hpp"
#include "pixie/runtime/Project.hpp"
#include "pixie/runtime/ProjectSession.hpp"
#include "pixie/runtime/World.hpp"

#include "Chips.hpp"
#include "CircuitBoard.hpp"
#include "Pieces.hpp"
#include "LogicSandboxProject.hpp"
#include "Wires.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: logic-shot <project folder> <out.png> [--zoom z] [--center x,y] [--seconds s] [--size WxH]\n");
        return 2;
    }
    double zoom = 1.0;
    double seconds = 3.0;
    int frames = 0;
    bool wires = true;
    bool reopenLast = false;
    bool paused = false;
    bool program = false;
    const CatalogEntry* example = nullptr;
    std::optional<CatalogPage> catalog;
    std::string_view search;
    pxPoint center(0.0, 0.0);
    int width = 1280;
    int height = 720;
    std::string_view keys;
    int pulses = 0;
    int irqAt = 0;
    std::string_view inside;
    std::string_view reveal;
    bool framed = false;
    std::optional<pxPoint> hover;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string_view option = argv[i];
        const char* value = argv[i + 1];
        if (option == "--zoom") {
            zoom = std::atof(value);
            framed = true;
        } else if (option == "--inside") {
            inside = value;
        } else if (option == "--reveal") {
            reveal = value;
        } else if (option == "--frames") {
            frames = std::atoi(value);
        } else if (option == "--seconds") {
            seconds = std::atof(value);
        } else if (option == "--center") {
            char* rest = nullptr;
            const double x = std::strtod(value, &rest);
            if (rest != nullptr && *rest == ',') {
                center = pxPoint(x, std::strtod(rest + 1, nullptr));
                framed = true;
            }
        } else if (option == "--hover") {
            char* rest = nullptr;
            const double x = std::strtod(value, &rest);
            if (rest != nullptr && *rest == ',') {
                hover = pxPoint(x, std::strtod(rest + 1, nullptr));
            }
        } else if (option == "--example") {
            example = FindExample(value);
            if (!example) { std::fprintf(stderr, "unknown example: %s\n", value); return 2; }
        } else if (option == "--catalog") {
            const std::string_view page = value;
            if (page == "basic" || page == "basics") catalog = CatalogPage::Basic;
            else if (page == "intermediate") catalog = CatalogPage::Intermediate;
            else if (page == "advanced") catalog = CatalogPage::Advanced;
            else if (page == "examples") catalog = CatalogPage::Examples;
            else return 2;
        } else if (option == "--search") {
            search = value;
        } else if (option == "--paused") {
            paused = std::string_view(value) == "on";
        } else if (option == "--reopen-last") {
            reopenLast = std::string_view(value) == "on";
        } else if (option == "--wires") {
            wires = std::string_view(value) != "off";
        } else if (option == "--pinpad") {
            keys = value;
        } else if (option == "--program") {
            program = std::string_view(value) == "on";
        } else if (option == "--pulses" || option == "--irq-at") {
            char* rest = nullptr;
            const auto n = std::strtol(value, &rest, 10);
            if (rest == value || *rest || n < 0 || n > 1024) return 2;
            (option == "--pulses" ? pulses : irqAt) = static_cast<int>(n);
        } else if (option == "--size") {
            char* rest = nullptr;
            width = static_cast<int>(std::strtol(value, &rest, 10));
            if (rest != nullptr && *rest == 'x') {
                height = static_cast<int>(std::strtol(rest + 1, nullptr, 10));
            }
        } else {
            std::fprintf(stderr, "unknown option %s\n", argv[i]);
            return 2;
        }
    }

    if ((example && reopenLast) || (pulses && (paused || !keys.empty()))) return 2;
    if (irqAt > pulses) return 2;
    pixie::Window window;
    if (!window.Create(width, height, "logic-shot", false)) {
        return 1;
    }
    window.MakeCurrent();
    int result = 1;
    if (pixie::LoadGl()) {
        pixie::ProjectSession session(pixie::CreateProject(), pixie::SessionSettings{});
        // Open the project scene by default; reopening a saved circuit is explicit.
        if (auto* game = dynamic_cast<LogicSandboxProject*>(&session.GetProject())) {
            game->SetReopenLast(reopenLast);
            game->SetMenusEnabled(false);
        }
        if (!session.OpenProject(argv[1]) || !session.Start({width, height}) || !session.Play()) {
            std::fprintf(stderr, "cannot open %s: %s\n", argv[1], session.Error().c_str());
        } else {
            // The cursor far off the hotbar and the circuit, so nothing is hovered.
            session.GetInput().SetCursor(pxPoint(width - 1.0, height - 1.0));
            pixie::World& world = session.GetWorld();
            auto& game = dynamic_cast<LogicSandboxProject&>(session.GetProject());
            auto& bench = game.GetSandbox();
            if (example) bench.ChooseCatalogEntry(world, *example);
            if (reopenLast || example) {
                session.Advance(1.0 / 60.0);
                if (example && bench.Lesson() != example) {
                    std::fprintf(stderr, "Example failed: %s\n", bench.Message().c_str());
                    return 1;
                }
            }
            if ((program || irqAt) && (!bench.Lesson() || !bench.Lesson()->Cpu8())) {
                std::fprintf(stderr, "Open an 8-bit CPU board to use --program or --irq-at.\n");
                return 2;
            }
            bench.GetPanel().SetShowWires(wires);
            if (bench.GetPanel().Paused() != paused) bench.GetPanel().TogglePause();
            if (!example && !paused) bench.GetPanel().SetSlowWires(false);
            std::size_t pieceCount = 0;
            std::size_t wireCount = 0;
            world.Each<const Piece>([&](pixie::Entity, const Piece&) { ++pieceCount; });
            world.Each<const Wire>([&](pixie::Entity, const Wire&) { ++wireCount; });
            std::printf("Loaded %zu pieces and %zu wires\n", pieceCount, wireCount);
            // The first pinpad at the top, or else in a chip (a device's).
            pixie::Entity pinpad;
            world.Each<const Piece>([&](pixie::Entity piece, const Piece& p) {
                if (p.kind == PieceKind::Pinpad && (!pinpad || (pinpad.Has<Inside>() && !piece.Has<Inside>()))) {
                    pinpad = piece;
                }
            });
            // Whether the pinpad has sent everything, no button is down, and nothing is left to happen;
            // never before the first step, which gives the pieces their state.
            bool begun = false;
            const auto settled = [&] {
                bool still = begun;
                world.Each<const Piece, const PieceState>([&](pixie::Entity, const Piece& p, const PieceState& state) {
                    still = still && !state.dirty && !(p.kind == PieceKind::Button && state.level) &&
                            !(p.kind == PieceKind::Pinpad && (state.phase != 0 || !state.presses.empty()));
                });
                world.Each<const WireState>([&](pixie::Entity, const WireState& state) { still = still && state.pending.empty(); });
                return still;
            };
            const auto button = [&](std::string_view label) {
                pixie::Entity found;
                world.Each<const Piece>([&](pixie::Entity piece, const Piece& p) {
                    if (p.kind == PieceKind::Button && p.label == label && (!found || (found.Has<Inside>() && !piece.Has<Inside>()))) {
                        found = piece;
                    }
                });
                return found;
            };
            std::size_t next = 0;
            pixie::Entity held;
            const bool clocked = pulses > 0;
            const int total = pulses;
            bool requesting = false;
            for (double t = 0.0; t < seconds; t += 1.0 / 60.0) {
                if (held) {
                    HoldButton(held, false);
                    held = {};
                } else if (irqAt && requesting != (total-pulses+1 == irqAt) && settled()) {
                    requesting = !requesting;
                    world.Each<Piece, PieceState>([&](pixie::Entity e, Piece& p, PieceState& state) {
                        if (!e.Has<Inside>() && p.kind == PieceKind::In && p.label == "IRQ0") {
                            p.on = requesting;
                            UpdateLook(e, false);
                            state.dirty = true;
                        }
                    });
                } else if (clocked && settled()) {
                    if (pulses == 0) break;
                    held = button("CLK");
                    if (!held) {
                        std::fprintf(stderr, "Missing CLK button.\n");
                        return 1;
                    }
                    HoldButton(held, true);
                    --pulses;
                } else if (next < keys.size() && settled()) {
                    if (keys[next] == 'A' || keys[next] == '=') {
                        held = button(keys[next] == 'A' ? "AC" : "compute");
                        if (held) {
                            HoldButton(held, true);
                        }
                        ++next;
                    } else if (keys[next] == '-' || keys[next] == '+') {
                        world.Each<Piece, PieceState>([&](pixie::Entity piece, Piece& p, PieceState& state) {
                            if ((p.kind == PieceKind::In || p.kind == PieceKind::Power) && p.label == "SUB") {
                                p.on = keys[next] == '-';
                                UpdateLook(piece, false);
                                state.dirty = true;
                            }
                        });
                        ++next;
                    } else {
                        // The pinpad's keys up to the next button, all at once: they wait their turn.
                        for (; next < keys.size() && std::string_view("A=-+").find(keys[next]) == std::string_view::npos; ++next) {
                            const char key = keys[next];
                            if (!pinpad) {
                                continue;
                            }
                            if (key >= '0' && key <= '9') {
                                PressPinpad(pinpad, key - '0');
                            } else if (key == 'C' || key == 'c') {
                                PressPinpad(pinpad, kPinpadClear);
                            } else if (key == 'K' || key == 'k') {
                                PressPinpad(pinpad, kPinpadOk);
                            }
                        }
                    }
                }
                session.Advance(1.0 / 60.0);
                begun = true;
            }
            if (clocked && (pulses || held || !settled())) {
                std::fprintf(stderr, "Clock sequence did not settle within --seconds.\n");
                return 1;
            }
            // The chips named revealed in place, as their gears would; paths apart by commas, each from
            // the top.
            for (std::string_view paths = reveal; !paths.empty();) {
                const std::size_t comma = paths.find(',');
                std::string_view rest = paths.substr(0, comma);
                paths = comma == std::string_view::npos ? std::string_view() : paths.substr(comma + 1);
                while (!rest.empty()) {
                    const std::size_t slash = rest.find('/');
                    const std::string_view name = rest.substr(0, slash);
                    rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
                    PlaceContents(world, nullptr);
                    pixie::Entity chip;
                    world.Each<const Chip>([&](pixie::Entity entity, const Chip& c) {
                        if (!chip && c.name == name && OnView(entity)) {
                            chip = entity;
                        }
                    });
                    if (!chip) {
                        std::fprintf(stderr, "no chip \"%.*s\" on view\n", static_cast<int>(name.size()), name.data());
                        break;
                    }
                    if (chip.Get<Chip>().board) RevealCircuitBoard(world, chip, true);
                    else RevealChip(world, chip, true);
                }
            }
            // Into the chips named, as a double click would go.
            bool entered = false;
            if (!inside.empty()) {
                std::string_view rest = inside;
                while (!rest.empty()) {
                    const std::size_t slash = rest.find('/');
                    const std::string_view name = rest.substr(0, slash);
                    rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
                    pixie::Entity chip;
                    world.Each<const Chip>([&](pixie::Entity entity, const Chip& c) {
                        if (!chip && c.name == name && OnView(entity)) {
                            chip = entity;
                        }
                    });
                    if (!chip) {
                        std::fprintf(stderr, "no chip \"%.*s\" on view\n", static_cast<int>(name.size()), name.data());
                        break;
                    }
                    bench.Enter(world, session.GetCamera(), chip);
                    if (const std::optional<Framing> framing = bench.TakeFraming()) {
                        session.GetCamera().SetCenter(framing->center);
                        session.GetCamera().SetZoom(framing->zoom);
                    }
                    entered = true;
                }
            }
            if ((!entered && !reopenLast && !example) || framed) {
                session.GetCamera().SetCenter(center);
                session.GetCamera().SetZoom(zoom);
            }
            // The cursor on the point asked, for a step, so the game sees it there.
            if (hover) {
                session.GetInput().SetCursor(session.GetCamera().WorldToScreen(*hover));
                session.Advance(1.0 / 60.0);
            }
            if (program) {
                session.GetInput().SetKey(static_cast<int>(pixie::Key::P), true);
                session.Advance(1.0 / 60.0);
                session.GetInput().SetKey(static_cast<int>(pixie::Key::P), false);
                session.Advance(1.0 / 60.0);
                if (!game.ProgramEditor().IsOpen()) {
                    std::fprintf(stderr, "Could not open Program ROM.\n");
                    return 1;
                }
            }
            if (catalog) {
                bench.OpenCatalog(*catalog);
                for (const char c : search) session.GetInput().AddTextInput(static_cast<char32_t>(c));
                session.Advance(1.0 / 60.0);
            }
            // Two frames: the first lets the game open or close chips for the new zoom.
            session.RenderToTarget();
            if (frames > 0) {
                // Frames as the player runs them, a step's worth of time each, timed apart: the
                // steps (with the game's BeforeStep), and the drawing (with its overlay and screen).
                using Clock = std::chrono::steady_clock;
                Clock::duration stepping{};
                Clock::duration drawing{};
                for (int f = 0; f < frames; ++f) {
                    const auto start = Clock::now();
                    session.Advance(1.0 / 60.0);
                    const auto stepped = Clock::now();
                    session.RenderToTarget();
                    glFinish();
                    drawing += Clock::now() - stepped;
                    stepping += stepped - start;
                }
                const auto ms = [&](Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count() / frames; };
                std::printf("%d frames at zoom %g: step %.3f ms, draw %.3f ms a frame\n", frames,
                            session.GetCamera().Zoom(), ms(stepping), ms(drawing));
            }
            if (pixie::RenderTarget capture; capture.Create({width, height})) {
                capture.Bind();
                session.Render(session.Alpha());
                const bool saved = pixie::SaveFramebufferPng(argv[2], capture.Size());
                pixie::RenderTarget::BindDefault();
                if (saved) {
                    std::printf("wrote %s\n", argv[2]);
                    result = 0;
                }
            }
        }
        session.Stop();
    }
    return result;
}
