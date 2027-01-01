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
};

LessonReadout ReadLesson(pixie::World& world, const CatalogEntry& lesson);
pxRect LessonBounds(pxVec2 view);
void DrawLesson(pixie::World& world, pixie::ScreenCanvas& screen, const CatalogEntry& lesson);
