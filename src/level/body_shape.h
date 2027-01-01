#pragma once

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <span>
#include <vector>

namespace vt
{
enum class BoardMaterial : std::uint8_t;

// Triangles that share a point look smooth there. Points repeated at one place make a sharp edge.
struct BodyMesh
{
    std::vector<glm::vec3> points;
    std::vector<std::array<std::uint32_t, 3>> triangles; // Counterclockwise from outside.
};

// The form of a body. Many bodies can share one. Heights are measured from the foot, in metres.
struct BodyShape
{
    BodyMesh shown;
    BodyMesh solid; // What the ball hits: closed, with few triangles. Without it the ball passes through.
};

// A body fixed to an object. The ball can hit it, but it does not hide the board behind it.
struct ObjectBody
{
    std::shared_ptr<const BodyShape> shape;
    glm::vec3 foot{0}; // From the centre of the seat and its reference plane.
    BoardMaterial material{};
};

// A solid of revolution. The profile lists radii and heights from the bottom to the top and starts and ends
// on the axis. A repeated point makes a sharp edge around the body.
BodyMesh revolve(std::span<const glm::vec2> profile, int sides);
// A ridge along the inside of a counterclockwise contour. The profile lists distances from the contour and
// heights: up the outer side, over the top, down the inner side and back. A repeated point makes a sharp
// edge, and so does a sharp corner of the contour.
BodyMesh sweep(std::span<const glm::vec2> contour, std::span<const glm::vec2> profile);

// Whether every edge joins two triangles that face the same way.
bool closedBody(const BodyMesh& mesh);
// Positive when the triangles of a closed body face outwards.
float bodyVolume(const BodyMesh& mesh);

// Narrow phase for a sphere and a triangle, in metres. Also handles degenerate faces.
double triangleDistanceSquared(glm::dvec3 point, glm::dvec3 a, glm::dvec3 b, glm::dvec3 c);
// True for a sphere crossing a face or enclosed entirely by a closed solid.
bool overlapsBody(const BodyMesh& mesh, glm::vec3 center, float radius);
} // namespace vt
