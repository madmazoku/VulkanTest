#pragma once

#include "board/mesh.h"
#include "play/world_frame.h"

namespace vt
{

ContactMaterial combineMaterials(const ContactMaterial& a, const ContactMaterial& b);

// What the ball ran into.
struct ImpactTarget
{
    BoardSurface surface = BoardSurface::Floor;
    BoardMaterial material = BoardMaterial::Smooth;
    MeshOwner owner;
};

struct BallContacts
{
    std::optional<FloorContact> floor;   // Support at the final pose.
    std::optional<FloorContact> landing; // Impact even when the ball rebounds within this step.
    float impactImpulse = 0;             // Largest normal collision impulse in this step (N·s).
    ImpactTarget impactTarget;           // Of that collision. Meaningless without an impulse.
};

// Integrate one sphere against the static mesh.
BallContacts advanceBall(const BoardMesh& mesh, const PhysicsSettings& physics, BallState& ball,
                         glm::vec3 acceleration, float seconds);

} // namespace vt
