#pragma once

#include "Catalog.hpp"
#include "Saves.hpp"

// Build an editable test fixture from the real pins. The old circuit remains intact on load failure.
SaveReport OpenPractice(pixie::World& world, const pixie::ComponentTypes& types, const CatalogEntry& entry,
                        std::vector<pixie::Entity>& added);
