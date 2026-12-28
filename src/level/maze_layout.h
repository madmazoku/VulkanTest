#pragma once
#include <glm/vec2.hpp>
#include <memory>
#include <optional>
#include <vector>

namespace vt
{
struct LevelLayout;

struct MazeSegment
{
    glm::vec2 a, b;
};

// The shape in board coordinates is shared across physics restarts and both views.
struct MazeLayout
{
    static constexpr float halfWidth = .18f;
    static constexpr float fillet = .15f;
    static constexpr float crownRadius = .06f;
    std::vector<MazeSegment> axes;
    std::vector<MazeSegment> passages; // A clear connection through every selected portal.
};

std::optional<MazeSegment> clipSegment(MazeSegment edge, glm::vec2 halfSize);
float distanceTo(glm::vec2 p, const MazeSegment& segment);
float distanceTo(const MazeSegment& a, const MazeSegment& b);
void generateMaze(LevelLayout& level, unsigned seed);
} // namespace vt
