#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>

namespace vt
{

struct BallSpec
{
    float radius = 0.40f;
    float mass = 0.43f;
    float inertiaRatio = 2.0f / 3.0f; // Moment of inertia / (mass * radius squared).
};

struct BoardPhysicsSettings
{
    BallSpec ball;
    float rollingResistance = 0.035f;
    float wallRestitution = 0.38f;
};

enum class BoardSurface : std::uint8_t
{
    Floor,
    West,
    East,
    South,
    North,
    Hole,
    Count
};

enum class BoardMaterial : std::uint8_t
{
    Checkerboard,
    Border,
    Hole,
    Grip
};

struct BoardMaterialRegion
{
    BoardSurface surface = BoardSurface::Floor;
    glm::vec2 center{0};
    float radius = 0;
    BoardMaterial material = BoardMaterial::Grip;
    bool operator==(const BoardMaterialRegion&) const = default;
};

inline constexpr std::size_t maxBoardMaterialRegions = 4;
inline constexpr float boardWallThickness = .24f;

struct BoardHole
{
    glm::vec2 center{0};
    float radius = 0; // A zero radius disables this slot.
    bool operator==(const BoardHole&) const = default;
};
inline constexpr std::size_t maxBoardHoles = 4;

struct BoardCheckpoint
{
    glm::vec2 center{0};
    float radius = 0; // A zero radius disables this slot.
};

struct LevelDefinition
{
    glm::vec2 halfSize{4, 5};
    glm::vec2 start{-2.5f, -3.5f};
    glm::vec2 goal{2.5f, 3.5f};
    BallSpec ball;
    float wallHeight = 0.64f;
    float startRadius = 0.61f;
    float goalRadius = 0.88f;
    float rollingResistance = BoardPhysicsSettings{}.rollingResistance; // Ball/floor pair.
    float wallRestitution = BoardPhysicsSettings{}.wallRestitution;     // Ball/wall pair.
    std::array<BoardHole, maxBoardHoles> holes{};
    std::array<BoardCheckpoint, 2> checkpoints{};
    std::array<BoardMaterialRegion, maxBoardMaterialRegions> materialRegions{};

    BoardPhysicsSettings physicsSettings() const
    {
        return {ball, rollingResistance, wallRestitution};
    }

    void setPhysicsSettings(const BoardPhysicsSettings& settings)
    {
        ball = settings.ball;
        rollingResistance = settings.rollingResistance;
        wallRestitution = settings.wallRestitution;
    }
};

struct BallState
{
    glm::vec3 position{0};
    glm::quat orientation{1, 0, 0, 0};
    glm::vec2 velocity{0};
    glm::vec3 angularVelocity{0};
};

enum class GoalState
{
    Outside,
    Attracting,
    Complete
};

struct WorldFrame
{
    BallState ball;
    glm::vec2 tiltRadians{0};
    GoalState goal = GoalState::Outside;
    float goalHold = 0; // Fraction of required time settled at the center.
    std::uint64_t tick = 0;
    std::uint32_t respawns = 0;
    bool falling = false;
    glm::vec2 fallOrigin{0}; // Position at the rim where the ball began to fall.
    std::optional<std::size_t> activeCheckpoint;
    std::optional<std::size_t> chargingCheckpoint;
    float checkpointHold = 0;
};

} // namespace vt
