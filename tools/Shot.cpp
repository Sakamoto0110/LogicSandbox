// logic-shot: a picture of the project as the player draws it, at a zoom and a center given on the
// command line, without anyone at the computer: the session plays for a while, then one frame is
// rendered into a hidden window's render target and saved as a PNG.
//
//   logic-shot <project folder> <out.png> [--zoom <z>] [--center <x>,<y>] [--seconds <s>]
//              [--size <width>x<height>] [--frames <n>]
//
// With --frames, it also times n frames at that zoom, the steps and the drawing apart, and prints
// the average of each.

#include "pixie/GlLoader.hpp"
#include "pixie/Image.hpp"
#include "pixie/runtime/Project.hpp"
#include "pixie/runtime/ProjectSession.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: logic-shot <project folder> <out.png> [--zoom z] [--center x,y] [--seconds s] [--size WxH]\n");
        return 2;
    }
    double zoom = 1.0;
    double seconds = 3.0;
    int frames = 0;
    pxPoint center(0.0, 0.0);
    int width = 1280;
    int height = 720;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string_view option = argv[i];
        const char* value = argv[i + 1];
        if (option == "--zoom") {
            zoom = std::atof(value);
        } else if (option == "--frames") {
            frames = std::atoi(value);
        } else if (option == "--seconds") {
            seconds = std::atof(value);
        } else if (option == "--center") {
            char* rest = nullptr;
            const double x = std::strtod(value, &rest);
            if (rest != nullptr && *rest == ',') {
                center = pxPoint(x, std::strtod(rest + 1, nullptr));
            }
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

    if (!glfwInit()) {
        return 1;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(width, height, "logic-shot", nullptr, nullptr);
    if (window == nullptr) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    int result = 1;
    if (pixie::LoadGl()) {
        pixie::ProjectSession session(pixie::CreateProject(), pixie::SessionSettings{});
        if (!session.OpenProject(argv[1]) || !session.Start({width, height}) || !session.Play()) {
            std::fprintf(stderr, "cannot open %s: %s\n", argv[1], session.Error().c_str());
        } else {
            // The cursor far off the hotbar and the circuit, so nothing is hovered.
            session.GetInput().SetCursor(pxPoint(width - 1.0, height - 1.0));
            for (double t = 0.0; t < seconds; t += 1.0 / 60.0) {
                session.Advance(1.0 / 60.0);
            }
            session.GetCamera().SetCenter(center);
            session.GetCamera().SetZoom(zoom);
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
                std::printf("%d frames at zoom %g: step %.3f ms, draw %.3f ms a frame\n", frames, zoom, ms(stepping), ms(drawing));
            }
            const unsigned texture = session.RenderToTarget();
            std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
            glGetTextureImage(texture, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixels.size()), pixels.data());
            // The texture's first row is the image's bottom; the PNG's is its top. Opaque, as on screen.
            std::vector<std::uint8_t> rows(pixels.size());
            const std::size_t stride = static_cast<std::size_t>(width) * 4;
            for (int y = 0; y < height; ++y) {
                std::copy_n(pixels.data() + static_cast<std::size_t>(height - 1 - y) * stride, stride,
                            rows.data() + static_cast<std::size_t>(y) * stride);
            }
            for (std::size_t i = 3; i < rows.size(); i += 4) {
                rows[i] = 255;
            }
            if (pixie::WriteFileBytes(argv[2], pixie::EncodePng(width, height, rows))) {
                std::printf("wrote %s\n", argv[2]);
                result = 0;
            }
        }
        session.Stop();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
