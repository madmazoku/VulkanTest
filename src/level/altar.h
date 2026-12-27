#pragma once

#include "level/level_definition.h"

namespace vt
{
// The ball starts here.
class StartAltar : public BoardObject
{
  public:
    // A zero hill height leaves the slab flat.
    explicit StartAltar(glm::vec2 center, float radius = .61f, float hillHeight = .4f * standardBallRadius);
};

// Activated by settling in the middle.
class GoalAltar : public BoardObject
{
  public:
    // A zero cup depth leaves the slab flat.
    explicit GoalAltar(glm::vec2 center, float radius = .88f, float cupDepth = .6f * standardBallRadius);
    std::optional<HoldRule> holdRule() const override;
};

// A flat slab. Activated by staying on it at any speed.
class CheckpointAltar : public BoardObject
{
  public:
    explicit CheckpointAltar(glm::vec2 center, float radius = .77f);
    std::optional<HoldRule> holdRule() const override;
};

// The place where a run starts. Its clock starts when the ball leaves the circle.
struct StartPlace
{
    glm::vec2 center{0};
    float radius = 0;
};

// The start altar, or a circle of one ball radius around the spawn point on a board without it.
StartPlace startPlace(const LevelDefinition& level);
} // namespace vt
