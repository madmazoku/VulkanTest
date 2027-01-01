#pragma once

#include "level/level_definition.h"

namespace vt
{
// Default pad radii. The ball must fit inside a pad.
inline constexpr float startPadRadius = .61f, goalPadRadius = .88f, checkpointPadRadius = .77f;
static_assert(startPadRadius > ballRadius && goalPadRadius > ballRadius && checkpointPadRadius > ballRadius);

// The altars are ordinary objects put together from a round slab, a carving and a behaviour.

// A zero hill height leaves the slab flat.
std::shared_ptr<const BoardObject> startAltar(glm::vec2 center, float radius = startPadRadius,
                                              float hillHeight = .16f);
// Finishes the run when the ball settles in the middle. A zero cup depth leaves the slab flat.
std::shared_ptr<const BoardObject> goalAltar(glm::vec2 center, float radius = goalPadRadius,
                                             float cupDepth = .24f);
// A flat slab. The ball captures it by staying on it at any speed and then respawns here.
std::shared_ptr<const BoardObject> checkpointAltar(glm::vec2 center, float radius = checkpointPadRadius);

// The objects with a carving, in board order. They live as long as the list.
std::vector<const BoardObject*> altarsOf(const BoardObjects& objects);
std::vector<const BoardObject*> altarsOf(const BoardObjects& objects, AltarKind kind);
// The first one of a kind, or null.
const BoardObject* findAltar(const BoardObjects& objects, AltarKind kind);
// The places in the list. They number the object states of a run.
std::vector<std::size_t> altarIndices(const BoardObjects& objects, AltarKind kind);

// The place where a run starts. Its clock starts when the ball leaves the circle.
struct StartPlace
{
    glm::vec2 center{0};
    float radius = 0;
};

// The object that starts the run, or a circle of one ball radius around the spawn point without it.
StartPlace startPlace(const LevelLayout& level);
} // namespace vt
