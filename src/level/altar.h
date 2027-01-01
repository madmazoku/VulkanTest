#pragma once

#include "level/level_definition.h"

namespace vt
{
// Default pad radii. The ball must fit inside a pad.
inline constexpr float startPadRadius = .61f, goalPadRadius = .88f, checkpointPadRadius = .77f;
static_assert(startPadRadius > ballRadius && goalPadRadius > ballRadius && checkpointPadRadius > ballRadius);

enum class AltarKind
{
    Start = gpu::startArtwork,
    Goal = gpu::goalArtwork,
    Checkpoint = gpu::checkpointArtwork
};

// A carved slab with one shared silhouette for the physical material and the drawing.
// The seat contains the artwork. The gaps between its stones inherit the terrain material.
class Altar : public BoardObject
{
  public:
    AltarKind kind() const
    {
        return kind_;
    }
    // Of the slab without its arrows.
    float radius() const
    {
        return radius_;
    }
    std::optional<BoardMaterial> materialAt(glm::vec2 point) const override;
    bool occupies(glm::vec2 point) const override;
    // The braking mosaic, or null if this design has no cup.
    const ObjectPart* cup() const
    {
        return cup_ ? &*cup_ : nullptr;
    }

  protected:
    Altar(FloorSeat seat, float radius, AltarKind kind);

  private:
    AltarKind kind_;
    float radius_;
    std::optional<ObjectPart> cup_;
};

// The ball starts here and returns here until it captures a checkpoint.
class StartAltar : public Altar
{
  public:
    // A zero hill height leaves the slab flat.
    explicit StartAltar(glm::vec2 center, float radius = startPadRadius, float hillHeight = .16f);
    void onRunStart(RunControl& run) const override;
};

// Finishes the run when the ball settles in the middle.
class GoalAltar : public Altar
{
  public:
    // A zero cup depth leaves the slab flat.
    explicit GoalAltar(glm::vec2 center, float radius = goalPadRadius, float cupDepth = .24f);
    std::optional<HoldRule> holdRule() const override;
    void onHold(RunControl& run) const override;
};

// A flat slab. The ball captures it by staying on it at any speed and then respawns here.
class CheckpointAltar : public Altar
{
  public:
    explicit CheckpointAltar(glm::vec2 center, float radius = checkpointPadRadius);
    std::optional<HoldRule> holdRule() const override;
    void onHold(RunControl& run) const override;
};

// The place where a run starts. Its clock starts when the ball leaves the circle.
struct StartPlace
{
    glm::vec2 center{0};
    float radius = 0;
};

// The start altar, or a circle of one ball radius around the spawn point on a board without it.
StartPlace startPlace(const LevelLayout& level);
} // namespace vt
