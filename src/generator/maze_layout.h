#pragma once
#include "level/level_definition.h"

namespace vt
{
// The lines a maze was drawn with. The level itself keeps only the areas made from them.
struct Maze
{
    std::vector<std::vector<glm::vec2>> walls; // The middle line of every wall.
    std::vector<Segment2> passages;            // A clear connection through every selected portal.

    // All straight pieces of the walls.
    std::vector<Segment2> axes() const;
};

// Fills an empty level with walls, altars, pits, stones and floors of columns. Adds the materials they need.
Maze generateMaze(LevelLayout& level, unsigned seed);
} // namespace vt
