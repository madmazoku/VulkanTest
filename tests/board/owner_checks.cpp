#include "board/mesh.h"
#include "board_checks.h"
#include "generator/random_level.h"
#include "level/contour.h"
#include <cmath>
#include <glm/geometric.hpp>
#include <vector>

namespace vt::checks
{
void triangleOwnerChecks()
{
    const auto level = makeRandomLevel(41);
    const BoardMesh mesh(level);
    const auto& objects = level.layout.objects;
    std::vector<int> objectFaces(objects.size()), pitFaces(mesh.pits().size());
    int wallFaces = 0, terrainFaces = 0;
    bool pits = true, seats = true, walls = true, terrain = true;
    for (const auto& triangle : mesh.triangles())
    {
        const auto [i, j, k] = triangle.vertices;
        const auto vertices = mesh.vertices();
        const auto middle = glm::vec2(vertices[i] + vertices[j] + vertices[k]) / 3.f;
        const auto owner = triangle.owner;
        const bool shaft = triangle.surface == BoardSurface::Hole || triangle.surface == BoardSurface::Lava;
        const bool floor = triangle.surface == BoardSurface::Floor;
        switch (owner.part)
        {
        case BoardPart::Pit:
            pits &= shaft && owner.index < mesh.pits().size();
            if (!pits)
                break;
            pits &= mesh.pits()[owner.index].closerThan(1e-3f, middle);
            ++pitFaces[owner.index];
            break;
        case BoardPart::Object:
        {
            // The bodies of an object stand inside its rim.
            seats &= (floor || triangle.surface == BoardSurface::Body) && owner.index < objects.size();
            if (!seats)
                break;
            const auto& seat = objects[owner.index]->seat();
            seats &= seat.rim.closerThan(1e-3f, middle);
            ++objectFaces[owner.index];
            break;
        }
        case BoardPart::Wall:
            walls &= !shaft && !floor;
            ++wallFaces;
            break;
        case BoardPart::Terrain:
            // Columns on the level of the floor also have sides.
            terrain &= floor || mesh.properties(triangle.material).fill != nullptr;
            // Slivers along the rim can round to either side.
            for (const auto& object : objects)
            {
                const auto& rim = object->seat().rim;
                terrain &= !rim.contains(middle) ||
                           glm::distance(middle, nearestOnContour(rim.outline, middle)) < 1e-3f;
            }
            ++terrainFaces;
            break;
        }
    }
    expect(pits && seats && walls && terrain && wallFaces > 0 && terrainFaces > 0,
           "Every triangle belongs to the part of the board it lies in");
    bool complete = true;
    for (int faces : objectFaces)
        complete &= faces > 0;
    for (int faces : pitFaces)
        complete &= faces > 0;
    expect(complete, "Every object and every pit owns its triangles");
}
} // namespace vt::checks
