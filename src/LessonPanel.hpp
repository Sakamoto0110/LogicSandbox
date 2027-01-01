#pragma once

#include "Catalog.hpp"
#include <string>
#include <utility>
#include <vector>

namespace pixie { class World; }

// Values come from the live circuit. Missing or ambiguous endpoints are shown as unavailable
// after the player edits the example. The calculator uses its own physical displays.
struct LessonReadout {
    std::vector<std::pair<std::string, std::string>> rows;
    std::string tip;
    int address = -1, instruction = -1, control = -1;
    std::string condition;
};

LessonReadout ReadLesson(pixie::World& world, const CatalogEntry& lesson);
pxRect LessonBounds(pxVec2 view, bool cpu8 = false);
pxRect Cpu8Button(pxVec2 view, int index);
void DrawLesson(pixie::World& world, pixie::ScreenCanvas& screen, const CatalogEntry& lesson, bool automatic = false);
