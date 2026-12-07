#pragma once

#include "board_mesh.h"

namespace vt
{

struct BoardVertex
{
    glm::vec3 position;
    glm::vec3 normal;
    float opacity = 1;
    glm::vec2 materialPoint{0};
};

// Indexed by BoardMesh vertex. The floor and rounded inner walls use smooth lighting normals.
std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh);

// Appends surface light and upright translucent strips to the renderer's level buffer.
void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const BoardHole> holes);

} // namespace vt
