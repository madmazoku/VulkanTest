#include "play/ball_contacts.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>

namespace vt
{
namespace
{

constexpr double skin = 2e-6;
constexpr double edgeTolerance = 1e-8;
constexpr float bounceThreshold = .25f;
constexpr float supportDistance = 1e-4f;
constexpr float supportDeparture = .001f;

struct Hit
{
    double time = std::numeric_limits<double>::infinity(); // Fraction of the requested sweep.
    glm::vec3 normal{0};
    glm::vec3 point{0};
    float penetration = 0;
    BoardSurface surface = BoardSurface::Floor;
    MeshOwner owner;
};

// First root at which the moving point enters the sphere (or infinite cylinder
// after projecting out its axis). The rationalized root avoids subtractive cancellation.
double entryTime(glm::dvec3 offset, glm::dvec3 travel, double radius)
{
    const double c = glm::dot(offset, offset) - radius * radius;
    if (c <= 0)
        return 0;
    const double closing = -glm::dot(offset, travel);
    if (closing <= 0)
        return 2;
    const double discriminant = closing * closing - glm::dot(travel, travel) * c;
    return discriminant >= 0 ? c / (closing + std::sqrt(discriminant)) : 2;
}

Hit sweep(const BoardMesh& mesh, glm::vec3 origin, glm::vec3 delta, float radius, bool floorOnly = false,
          const glm::vec3* supportingVelocity = nullptr)
{
    Hit hit;
    const glm::dvec3 start(origin), travel(delta);
    for (auto index : mesh.candidates(origin, origin + delta, radius + float(skin)))
    {
        const auto& tri = mesh.triangles()[index];
        if (tri.surface == BoardSurface::Lava)
            continue; // The hazard consumes the ball on contact.
        if (floorOnly && tri.surface != BoardSurface::Floor)
            continue;
        const glm::dvec3 n(tri.normal);
        const auto vertices = mesh.vertices();
        const glm::dvec3 p[]{vertices[tri.vertices[0]], vertices[tri.vertices[1]], vertices[tri.vertices[2]]};
        const auto consider = [&](double t, glm::dvec3 normal, glm::dvec3 point, double depth)
        {
            if (floorOnly && normal.z < .5)
                return;
            if (supportingVelocity)
            {
                const double speed = glm::dot(glm::dvec3(*supportingVelocity), normal);
                if (speed < -bounceThreshold || speed > supportDeparture)
                    return;
            }
            if (glm::dot(normal, n) < -edgeTolerance || (depth <= skin && glm::dot(travel, normal) >= -1e-10))
                return;
            // At simultaneous intersections prefer the deeper overlap, otherwise keep mesh order.
            if (t > hit.time || (t == hit.time && depth <= hit.penetration))
                return;
            hit = {t, glm::vec3(normal), glm::vec3(point), float(depth), tri.surface, tri.owner};
        };
        const double height = glm::dot(start - p[0], n);
        const double speed = glm::dot(travel, n);
        const double faceTime = height <= radius ? 0 : (speed < 0 ? (radius - height) / speed : 2);
        if (height >= -skin && faceTime <= 1 && faceTime <= hit.time)
        {
            const auto center = start + faceTime * travel;
            const auto point = center - n * glm::dot(center - p[0], n);
            bool inside = true;
            for (int e = 0; e < 3; ++e)
            {
                const auto edge = p[(e + 1) % 3] - p[e];
                if (glm::dot(glm::cross(edge, point - p[e]), n) < -edgeTolerance * glm::length(edge))
                    inside = false;
            }
            if (inside)
                consider(faceTime, n, point, std::max(0.0, radius - height));
        }
        for (int e = 0; e < 3; ++e)
        {
            const int next = (e + 1) % 3;
            if (tri.exposedEdges[e])
            {
                const auto edge = p[next] - p[e];
                const double length = glm::length(edge);
                const auto axis = edge / length;
                const auto offset = start - p[e];
                const auto radial = offset - axis * glm::dot(offset, axis);
                const auto radialTravel = travel - axis * glm::dot(travel, axis);
                const double t = entryTime(radial, radialTravel, radius);
                if (t <= 1 && t <= hit.time)
                {
                    const double along = glm::dot(offset + t * travel, axis);
                    const auto separation = radial + t * radialTravel;
                    const double distance = glm::length(separation);
                    if (along >= 0 && along <= length && distance > edgeTolerance &&
                        glm::dot(separation, glm::cross(n, axis)) <= edgeTolerance)
                        consider(t, separation / distance, p[e] + along * axis,
                                 std::max(0.0, radius - distance));
                }
            }
            if (!tri.exposedEdges[e] && !tri.exposedEdges[(e + 2) % 3])
                continue;
            const auto offset = start - p[e];
            const double t = entryTime(offset, travel, radius);
            if (t > 1 || t > hit.time)
                continue;
            const auto separation = offset + t * travel;
            const double distance = glm::length(separation);
            if (distance > edgeTolerance && glm::dot(separation, p[next] - p[e]) <= edgeTolerance &&
                glm::dot(separation, p[(e + 2) % 3] - p[e]) <= edgeTolerance)
                consider(t, separation / distance, p[e], std::max(0.0, radius - distance));
        }
    }
    return hit;
}

void advancePose(BallState& ball, float seconds)
{
    ball.position += ball.velocity * seconds;
    const float spin = glm::length(ball.angularVelocity);
    if (spin > 0 && seconds > 0)
        ball.orientation =
            glm::normalize(glm::angleAxis(spin * seconds, ball.angularVelocity / spin) * ball.orientation);
}

float resolve(BallState& ball, const BallSpec& spec, glm::vec3 n, const ContactMaterial& contact, bool impact)
{
    // All impulses below are per unit mass. With I = k*m*r², m cancels for a single sphere
    // colliding with an immovable surface. Changing k still changes the angular response.
    const float approach = -glm::dot(ball.velocity, n);
    if (approach <= 0)
        return 0;
    const float normalImpulse = approach * (impact ? 1 + contact.restitution : 1);
    ball.velocity += normalImpulse * n;
    const glm::vec3 arm = -spec.radius * n;
    const glm::vec3 atContact = ball.velocity + glm::cross(ball.angularVelocity, arm);
    const glm::vec3 slip = atContact - glm::dot(atContact, n) * n;
    const float slipSpeed = glm::length(slip);
    const float stickImpulse = slipSpeed * spec.inertiaRatio / (1 + spec.inertiaRatio);
    const bool sticks = stickImpulse <= contact.staticFriction * normalImpulse;
    if (slipSpeed > 0)
    {
        const float magnitude = sticks ? stickImpulse : contact.slidingFriction * normalImpulse;
        const glm::vec3 impulse = -(magnitude / slipSpeed) * slip;
        ball.velocity += impulse;
        ball.angularVelocity += glm::cross(arm, impulse) / (spec.inertiaRatio * spec.radius * spec.radius);
    }
    // Model a finite contact patch. The normal component of spin causes no slip at its
    // center, but the patch exerts a torque proportional to the normal load.
    constexpr float effectivePatchRadiusRatio = .10f;
    const float spinResistance =
        effectivePatchRadiusRatio * contact.slidingFriction + contact.rollingResistance;
    const float maxSpinDrop = spinResistance * normalImpulse / (spec.inertiaRatio * spec.radius);
    const float normalSpin = glm::dot(ball.angularVelocity, n);
    ball.angularVelocity -= std::clamp(normalSpin, -maxSpinDrop, maxSpinDrop) * n;
    if (impact)
        return spec.mass * normalImpulse;
    if (!sticks)
        return 0;
    // Couple the loss in tangent velocity and rolling speed to preserve no-slip rolling.
    const auto tangent = ball.velocity - glm::dot(ball.velocity, n) * n;
    const float speed = glm::length(tangent);
    const float loss = contact.rollingResistance * normalImpulse / (1 + spec.inertiaRatio);
    if (speed > 0)
    {
        const auto change = -std::min(1.0f, loss / speed) * tangent;
        ball.velocity += change;
        ball.angularVelocity += glm::cross(n, change) / spec.radius;
    }
    if (glm::length(ball.angularVelocity) < 1e-6f)
        ball.angularVelocity = {};
    return 0;
}

} // namespace

ContactMaterial combineMaterials(const ContactMaterial& a, const ContactMaterial& b)
{
    return {std::sqrt(a.staticFriction * b.staticFriction), std::sqrt(a.slidingFriction * b.slidingFriction),
            a.rollingResistance + b.rollingResistance, a.restitution * b.restitution};
}

BallContacts advanceBall(const BoardMesh& mesh, const PhysicsSettings& physics, BallState& ball,
                         glm::vec3 acceleration, float seconds)
{
    BallContacts contacts;
    ball.velocity += acceleration * seconds;
    float remaining = seconds;
    for (int iteration = 0; iteration < 12 && remaining > 0; ++iteration)
    {
        const auto hit = sweep(mesh, ball.position, remaining * ball.velocity, physics.ball.radius);
        if (hit.time > 1)
        {
            advancePose(ball, remaining);
            break;
        }
        const float elapsed = remaining * static_cast<float>(hit.time);
        advancePose(ball, elapsed);
        remaining -= elapsed;
        if (hit.penetration > skin)
            ball.position += (hit.penetration + float(skin)) * hit.normal;
        bool impact = -glm::dot(ball.velocity, hit.normal) > bounceThreshold;
        if (impact && hit.surface == BoardSurface::Floor)
        {
            // A concave transition can close quickly against the next face while the
            // sphere is still supported by its previous face. A landing has no such support.
            const auto support = sweep(mesh, ball.position, {0, 0, -supportDistance}, physics.ball.radius,
                                       true, &ball.velocity);
            impact = support.time > 1;
        }
        const auto material = mesh.materialAt(hit.surface, hit.point);
        const float impulse = resolve(
            ball, physics.ball, hit.normal,
            combineMaterials(physics.ball.material, physics.surfaces[static_cast<std::size_t>(material)]),
            impact);
        if (impulse > contacts.impactImpulse)
        {
            contacts.impactImpulse = impulse;
            contacts.impactTarget = {hit.surface, material, hit.owner};
        }
        if (impact && hit.surface == BoardSurface::Floor)
            contacts.landing = FloorContact{
                material, glm::length(ball.velocity - glm::dot(ball.velocity, hit.normal) * hit.normal),
                glm::vec2(hit.point)};
        // If a contact manifold consumes the budget, leave the body at its last safe pose.
    }
    const auto support = sweep(mesh, ball.position, {0, 0, -supportDistance}, physics.ball.radius, true);
    if (support.time <= 1)
    {
        const float normalSpeed = glm::dot(ball.velocity, support.normal);
        if (normalSpeed <= supportDeparture)
            contacts.floor = FloorContact{mesh.materialAt(support.surface, support.point),
                                          glm::length(ball.velocity - normalSpeed * support.normal),
                                          glm::vec2(support.point)};
    }
    return contacts;
}

} // namespace vt
