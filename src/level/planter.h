#pragma once

#include "level/level_definition.h"

namespace vt
{
struct PlanterMaterials
{
    BoardMaterial bedding, stone, paleStone; // Of the kerb.
    BoardMaterial vase, leaves, petals;
};

// Adds the materials of a planter to the table of a board.
PlanterMaterials addPlanterMaterials(SurfaceMaterials& table);

// The edge of a planter. The tip of the leaf points in the direction of the angle, in radians.
std::vector<glm::vec2> planterContour(glm::vec2 center, float angle);

// A bed of flowers in the form of a leaf. The ball fits into the bay at the stalk, but not into the slits at
// the sides. The bed is raised: a rolling ball bounces off its kerb, a hopping one lands on the soil and can
// hop off again. The vase is too high for a hop, and the ball rolls through the flowers.
std::shared_ptr<const BoardObject> leafPlanter(glm::vec2 center, float angle,
                                               const PlanterMaterials& materials);
} // namespace vt
