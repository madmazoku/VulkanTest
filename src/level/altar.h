#pragma once

#include "level/level_definition.h"

namespace vt
{
class StartAltar : public BoardObject
{
  public:
    // A zero hill height leaves the slab flat.
    StartAltar(glm::vec2 center, float radius, float hillHeight);
};

// Activated by settling in the middle.
class GoalAltar : public BoardObject
{
  public:
    // A zero cup depth leaves the slab flat.
    GoalAltar(glm::vec2 center, float radius, float cupDepth);
    std::optional<HoldRule> holdRule() const override;
};

// Activated by staying on the pad at any speed.
class CheckpointAltar : public BoardObject
{
  public:
    CheckpointAltar(std::size_t index, const BoardCheckpoint& pad);
    std::optional<HoldRule> holdRule() const override;
    std::size_t index() const // In LevelLayout::checkpoints.
    {
        return index_;
    }

  private:
    std::size_t index_;
    BoardCheckpoint pad_;
};
} // namespace vt
