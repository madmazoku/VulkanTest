#include "play/ball_contacts.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>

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
    BoardMaterial material = BoardMaterial::Lawn;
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

// A candidate in double precision, before the contact policy selects a hit.
struct ContactCandidate
{
    double time;
    glm::dvec3 normal;
    glm::dvec3 point;
    double depth;
};

struct SweepPath
{
    glm::dvec3 start, travel;
    double radius;
};

// Intersection with the interior of the triangle.
std::optional<ContactCandidate> faceContact(const SweepPath& path, const glm::dvec3 (&p)[3], glm::dvec3 n,
                                            double latest)
{
    const double height = glm::dot(path.start - p[0], n);
    const double speed = glm::dot(path.travel, n);
    const double t = height <= path.radius ? 0 : (speed < 0 ? (path.radius - height) / speed : 2);
    if (!(height >= -skin && t <= 1 && t <= latest))
        return {};
    const auto center = path.start + t * path.travel;
    const auto point = center - n * glm::dot(center - p[0], n);
    for (int e = 0; e < 3; ++e)
    {
        const auto edge = p[(e + 1) % 3] - p[e];
        if (glm::dot(glm::cross(edge, point - p[e]), n) < -edgeTolerance * glm::length(edge))
            return {};
    }
    return ContactCandidate{t, n, point, std::max(0.0, path.radius - height)};
}

// Intersection with a finite cylinder around an exposed edge.
std::optional<ContactCandidate> edgeContact(const SweepPath& path, glm::dvec3 a, glm::dvec3 b, glm::dvec3 n,
                                            double latest)
{
    const auto edge = b - a;
    const double length = glm::length(edge);
    const auto axis = edge / length;
    const auto offset = path.start - a;
    const auto radial = offset - axis * glm::dot(offset, axis);
    const auto radialTravel = path.travel - axis * glm::dot(path.travel, axis);
    const double t = entryTime(radial, radialTravel, path.radius);
    if (!(t <= 1 && t <= latest))
        return {};
    const double along = glm::dot(offset + t * path.travel, axis);
    const auto separation = radial + t * radialTravel;
    const double distance = glm::length(separation);
    if (!(along >= 0 && along <= length && distance > edgeTolerance &&
          glm::dot(separation, glm::cross(n, axis)) <= edgeTolerance))
        return {};
    return ContactCandidate{t, separation / distance, a + along * axis,
                            std::max(0.0, path.radius - distance)};
}

// Intersection with the sphere around a vertex, outside its adjacent edges.
std::optional<ContactCandidate> vertexContact(const SweepPath& path, glm::dvec3 vertex, glm::dvec3 next,
                                              glm::dvec3 previous, double latest)
{
    const auto offset = path.start - vertex;
    const double t = entryTime(offset, path.travel, path.radius);
    if (t > 1 || t > latest)
        return {};
    const auto separation = offset + t * path.travel;
    const double distance = glm::length(separation);
    if (!(distance > edgeTolerance && glm::dot(separation, next - vertex) <= edgeTolerance &&
          glm::dot(separation, previous - vertex) <= edgeTolerance))
        return {};
    return ContactCandidate{t, separation / distance, vertex, std::max(0.0, path.radius - distance)};
}

enum class ContactQuery
{
    Motion,
    FloorSupport,
    ExistingSupport
};

Hit sweep(const BoardMesh& mesh, glm::vec3 origin, glm::vec3 delta, ContactQuery query,
          glm::vec3 velocity = {})
{
    Hit hit;
    const SweepPath path{glm::dvec3(origin), glm::dvec3(delta), ballRadius};
    const bool floorOnly = query != ContactQuery::Motion;
    // A resolved velocity can still point into the face by its rounding error, and no impulse can remove
    // that.
    const double grazing = 1e-10 + 1e-6 * glm::length(path.travel);
    for (auto index : mesh.candidates(origin, origin + delta, ballRadius + float(skin)))
    {
        const auto& tri = mesh.triangles()[index];
        if (tri.surface == BoardSurface::Lava)
            continue; // The hazard consumes the ball on contact.
        if (floorOnly && tri.surface != BoardSurface::Floor)
            continue;
        const glm::dvec3 n(tri.normal);
        const auto vertices = mesh.vertices();
        const glm::dvec3 p[]{vertices[tri.vertices[0]], vertices[tri.vertices[1]], vertices[tri.vertices[2]]};
        const auto consider = [&](const std::optional<ContactCandidate>& candidate)
        {
            if (!candidate)
                return;
            const auto& [t, normal, point, depth] = *candidate;
            if (floorOnly && normal.z < .5)
                return;
            if (query == ContactQuery::ExistingSupport)
            {
                const double speed = glm::dot(glm::dvec3(velocity), normal);
                if (speed < -bounceThreshold || speed > supportDeparture)
                    return;
            }
            if (glm::dot(normal, n) < -edgeTolerance ||
                (depth <= skin && glm::dot(path.travel, normal) >= -grazing))
                return;
            // At simultaneous intersections prefer the deeper overlap, otherwise keep mesh order.
            if (t > hit.time || (t == hit.time && depth <= hit.penetration))
                return;
            hit = {t,           glm::vec3(normal), glm::vec3(point), float(depth),
                   tri.surface, tri.owner,         tri.material};
        };
        consider(faceContact(path, p, n, hit.time));
        for (int e = 0; e < 3; ++e)
        {
            const int next = (e + 1) % 3;
            const int previous = (e + 2) % 3;
            if (tri.exposedEdges[e])
                consider(edgeContact(path, p[e], p[next], n, hit.time));
            if (tri.exposedEdges[e] || tri.exposedEdges[previous])
                consider(vertexContact(path, p[e], p[next], p[previous], hit.time));
        }
    }
    return hit;
}

Hit sweepMotion(const BoardMesh& mesh, glm::vec3 origin, glm::vec3 delta)
{
    return sweep(mesh, origin, delta, ContactQuery::Motion);
}

Hit findFloorSupport(const BoardMesh& mesh, glm::vec3 position)
{
    return sweep(mesh, position, {0, 0, -supportDistance}, ContactQuery::FloorSupport);
}

Hit findExistingSupport(const BoardMesh& mesh, const BallState& ball)
{
    return sweep(mesh, ball.position, {0, 0, -supportDistance}, ContactQuery::ExistingSupport, ball.velocity);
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
    const glm::vec3 arm = -ballRadius * n;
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
        ball.angularVelocity += glm::cross(arm, impulse) / (spec.inertiaRatio * ballRadius * ballRadius);
    }
    // Model a finite contact patch. The normal component of spin causes no slip at its
    // center, but the patch exerts a torque proportional to the normal load.
    constexpr float effectivePatchRadiusRatio = .10f;
    const float spinResistance =
        effectivePatchRadiusRatio * contact.slidingFriction + contact.rollingResistance;
    const float maxSpinDrop = spinResistance * normalImpulse / (spec.inertiaRatio * ballRadius);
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
        ball.angularVelocity += glm::cross(n, change) / ballRadius;
    }
    if (glm::length(ball.angularVelocity) < 1e-6f)
        ball.angularVelocity = {};
    return 0;
}

// A contact that was resolved a moment ago, at this position of the ball.
struct Touch
{
    glm::vec3 normal, position;
};

// Where the floor rises towards a wall, leaving one of them pushes the ball into the other. Taken in turns,
// they would use up the whole step on the spot. Leave both at once and keep the motion along the crease.
void slideBetween(BallState& ball, const Touch& before, glm::vec3 n)
{
    constexpr float touching = 1e-5f;
    constexpr float departure = 1e-5f; // Above rounding errors, too slow to open a gap.
    const float across = glm::dot(before.normal, n);
    const bool narrow = across < -1e-4f && across > -.999f; // Less than a right angle between the faces.
    if (!narrow || glm::dot(ball.position - before.position, before.normal) > touching)
        return;
    const float first = departure - glm::dot(ball.velocity, before.normal),
                second = departure - glm::dot(ball.velocity, n);
    const float scale = 1 / (1 - across * across);
    const float firstImpulse = scale * (first - across * second),
                secondImpulse = scale * (second - across * first);
    if (firstImpulse > 0 && secondImpulse > 0)
        ball.velocity += firstImpulse * before.normal + secondImpulse * n;
}

} // namespace

ContactMaterial combineMaterials(const ContactMaterial& a, const ContactMaterial& b)
{
    return {std::sqrt(a.staticFriction * b.staticFriction), std::sqrt(a.slidingFriction * b.slidingFriction),
            a.rollingResistance + b.rollingResistance, a.restitution * b.restitution};
}

BallContacts advanceBall(const BoardMesh& mesh, const BallSpec& spec, BallState& ball, glm::vec3 acceleration,
                         float seconds)
{
    BallContacts contacts;
    ball.velocity += acceleration * seconds;
    float remaining = seconds;
    std::optional<Touch> touch;
    for (int iteration = 0; iteration < 12 && remaining > 0; ++iteration)
    {
        const auto hit = sweepMotion(mesh, ball.position, remaining * ball.velocity);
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
            const auto support = findExistingSupport(mesh, ball);
            impact = support.time > 1;
        }
        const auto material =
            hit.surface == BoardSurface::Floor ? mesh.floorMaterialAt(hit.point) : hit.material;
        const float impulse =
            resolve(ball, spec, hit.normal,
                    combineMaterials(spec.material, mesh.properties(material).contact), impact);
        if (touch)
            slideBetween(ball, *touch, hit.normal);
        touch = Touch{hit.normal, ball.position};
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
    const auto support = findFloorSupport(mesh, ball.position);
    if (support.time <= 1)
    {
        const float normalSpeed = glm::dot(ball.velocity, support.normal);
        if (normalSpeed <= supportDeparture)
            contacts.floor = FloorContact{mesh.floorMaterialAt(support.point),
                                          glm::length(ball.velocity - normalSpeed * support.normal),
                                          glm::vec2(support.point)};
    }
    return contacts;
}

} // namespace vt
