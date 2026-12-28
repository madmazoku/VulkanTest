#include "board/floor_grid.h"
#include "level/board_error.h"
#include "level/contour.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <utility>

namespace vt
{
namespace
{
float snapToLine(float value, const std::vector<float>& axis, float tolerance)
{
    const auto near = std::lower_bound(axis.begin(), axis.end(), value - tolerance);
    return near != axis.end() && std::abs(*near - value) < tolerance ? *near : value;
}

std::size_t index(const std::vector<float>& lines, double p)
{
    return std::clamp<std::size_t>(std::upper_bound(lines.begin(), lines.end(), p) - lines.begin(), 1,
                                   lines.size() - 1) -
           1;
}

double turn(glm::vec2 a, glm::vec2 b, glm::vec2 c)
{
    return glm::determinant(glm::dmat2(glm::dvec2(b) - glm::dvec2(a), glm::dvec2(c) - glm::dvec2(a)));
}

struct EdgeTests
{
    double ab, bc, ca;
    bool inside() const
    {
        return ab >= 0 && bc >= 0 && ca >= 0;
    }
};

bool insideCircumcircle(const std::array<glm::vec2, 3>& triangle, glm::vec2 p, const EdgeTests& edges)
{
    const auto distSq = [&](glm::vec2 v)
    {
        const auto q = glm::dvec2(v) - glm::dvec2(p);
        return glm::dot(q, q);
    };
    const auto [a, b, c] = triangle;
    return edges.ab * distSq(c) + edges.bc * distSq(a) + edges.ca * distSq(b) > 0;
}

enum class EarQuality
{
    Rejected,
    Allowed,
    EmptyCircle
};

// Clip only inside the crossed triangle. Prefer empty circumcircles to avoid
// leaving long, extremely narrow triangles between a chord and a grid corner.
void fillPolygon(MeshBuilder& mesh, std::vector<glm::vec2>& points)
{
    while (points.size() >= 3)
    {
        std::size_t ear = points.size();
        EarQuality best = EarQuality::Rejected;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const auto a = points[(i + points.size() - 1) % points.size()], b = points[i],
                       c = points[(i + 1) % points.size()];
            const auto area = turn(a, b, c);
            if (area <= 0)
                continue;
            EarQuality score = EarQuality::EmptyCircle;
            for (auto p : points)
            {
                if (p == a || p == b || p == c)
                    continue;
                const EdgeTests edges{turn(a, b, p), turn(b, c, p), turn(c, a, p)};
                if (edges.inside())
                {
                    score = EarQuality::Rejected;
                    break;
                }
                if (insideCircumcircle({a, b, c}, p, edges))
                    score = EarQuality::Allowed;
            }
            if (score > best)
            {
                ear = i;
                best = score;
            }
            if (best == EarQuality::EmptyCircle)
                break;
        }
        if (ear == points.size())
            throw BoardError("Invalid floor contour");
        mesh.triangle(BoardSurface::Floor, {points[(ear + points.size() - 1) % points.size()], 0},
                      {points[ear], 0}, {points[(ear + 1) % points.size()], 0});
        points.erase(points.begin() + ear);
    }
}

// Parameter along the triangle perimeter in [0, 3): horizontal [0, 1), vertical [1, 2), diagonal [2, 3).
double perimeterCoordinate(glm::vec2 p, glm::vec2 lo, glm::vec2 hi)
{
    const auto t = (glm::dvec2(p) - glm::dvec2(lo)) / (glm::dvec2(hi) - glm::dvec2(lo));
    if (p.y == lo.y)
        return t.x;
    if (p.x == hi.x)
        return 1 + t.y;
    return 3 - t.x;
}

// Join each open cut endpoint to the next cut start along the triangle boundary.
void closeCellLoops(std::vector<Segment2>& edges, const std::array<glm::vec2, 3>& corners, glm::vec2 lo,
                    glm::vec2 hi)
{
    const auto along = [&](glm::vec2 p) { return perimeterCoordinate(p, lo, hi); };
    std::vector<glm::vec2> starts, ends;
    for (auto [a, b] : edges)
    {
        if (std::ranges::none_of(edges, [&](auto e) { return e.b == a; }))
            starts.push_back(a);
        if (std::ranges::none_of(edges, [&](auto e) { return e.a == b; }))
            ends.push_back(b);
    }
    std::ranges::sort(starts, {}, along);
    if (starts.size() != ends.size())
        throw BoardError("Unpaired floor cut");
    for (auto p : ends)
    {
        const double from = along(p);
        auto next = std::ranges::upper_bound(starts, from, {}, along);
        const bool wrap = next == starts.end();
        const auto target = wrap ? starts.front() : *next;
        const double to = along(target) + (wrap ? 3 : 0);
        for (int j = int(from) + 1; j < to; ++j)
        {
            edges.push_back({p, corners[j % 3]});
            p = corners[j % 3];
        }
        edges.push_back({p, target});
    }
}

void fillCell(MeshBuilder& mesh, FloorCell& cell, glm::vec2 lo, glm::vec2 hi)
{
    auto& edges = cell.edges;
    // Upper triangles start at the opposite corner. In both orientations
    // the three edges run horizontally, vertically, then along the diagonal.
    const std::array corners{lo, glm::vec2(hi.x, lo.y), hi};
    if (edges.empty())
    {
        if (!cell.covered)
            mesh.triangle(BoardSurface::Floor, {lo, 0}, {corners[1], 0}, {hi, 0});
        return;
    }
    closeCellLoops(edges, corners, lo, hi);
    std::vector<glm::vec2> loop;
    while (!edges.empty())
    {
        loop.clear();
        auto p = edges.back().a;
        do
        {
            loop.push_back(p);
            auto it = std::ranges::find(edges, p, &Segment2::a);
            if (it == edges.end())
                throw BoardError("Open floor contour");
            p = it->b;
            *it = edges.back();
            edges.pop_back();
        } while (p != loop.front());
        fillPolygon(mesh, loop);
    }
}

} // namespace

FloorGrid::FloorGrid(std::vector<float> xs, std::vector<float> ys)
    : xs_(std::move(xs)), ys_(std::move(ys)), cells_((xs_.size() - 1) * (ys_.size() - 1))
{
}

void FloorGrid::segment(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut)
{
    const auto start = cut.size();
    crossLines(a, b, cut);
    mergeCorners(cut, start);
    crossDiagonals(b, cut, start);
}

void FloorGrid::crossLines(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut) const
{
    const auto start = cut.size();
    cut.push_back(a);
    for (int axis = 0; axis < 2; ++axis)
    {
        const auto& lines = axis ? ys_ : xs_;
        const auto end = std::max(a[axis], b[axis]);
        for (auto it = std::upper_bound(lines.begin(), lines.end(), std::min(a[axis], b[axis]));
             it != lines.end() && *it < end; ++it)
        {
            const double t = (double(*it) - a[axis]) / (double(b[axis]) - a[axis]);
            glm::vec2 p = glm::mix(glm::dvec2(a), glm::dvec2(b), t);
            p[axis] = *it;
            if (p != a && p != b)
                cut.push_back(p);
        }
    }
    auto first = cut.begin() + start;
    std::sort(first, cut.end(),
              [&](auto u, auto v) { return glm::dot(u - a, b - a) < glm::dot(v - a, b - a); });
    cut.erase(std::unique(first, cut.end()), cut.end());
}

void FloorGrid::mergeCorners(std::vector<glm::vec2>& cut, std::size_t start) const
{
    for (auto i = start + 1; i < cut.size(); ++i)
    {
        auto& p = cut[i];
        const glm::vec2 corner{snapToLine(p.x, xs_, 1.e-5f), snapToLine(p.y, ys_, 1.e-5f)};
        if (corner.x != xs_[index(xs_, corner.x)] || corner.y != ys_[index(ys_, corner.y)])
            continue;
        // If either crossing hits a corner, merge the two events. Keeping
        // the second one would walk back along a grid edge.
        const auto shares = [&](glm::vec2 v) { return v.x == corner.x || v.y == corner.y; };
        p = corner;
        if (i > start + 1 && shares(cut[i - 1]))
        {
            cut.erase(cut.begin() + i - 1);
            --i;
        }
        if (i + 1 < cut.size() && shares(cut[i + 1]))
            cut.erase(cut.begin() + i + 1);
    }
}

void FloorGrid::crossDiagonals(glm::vec2 b, std::vector<glm::vec2>& cut, std::size_t start)
{
    for (auto i = start; i < cut.size(); ++i)
    {
        const auto u = cut[i], v = i + 1 < cut.size() ? cut[i + 1] : b;
        const auto mid = (glm::dvec2(u) + glm::dvec2(v)) * .5;
        const auto x = index(xs_, mid.x), y = index(ys_, mid.y);
        const glm::vec2 lo{xs_[x], ys_[y]}, hi{xs_[x + 1], ys_[y + 1]};
        auto& pair = at(x, y);
        // A contour endpoint resting on a diagonal must not produce
        // a second point a few ULPs away. Never move a grid crossing.
        const double tolerance = 1.e-5 * glm::distance(lo, hi);
        const auto side = [&](glm::vec2 p)
        {
            const auto value = turn(lo, hi, p);
            const bool interior = p.x != lo.x && p.x != hi.x && p.y != lo.y && p.y != hi.y;
            return interior && std::abs(value) < tolerance ? 0. : value;
        };
        const double du = side(u), dv = side(v);
        if (du * dv < 0)
        {
            const glm::vec2 w = glm::mix(glm::dvec2(u), glm::dvec2(v), du / (du - dv));
            if (w != u && w != v && w != lo && w != hi)
            {
                pair[du > 0].edges.push_back({w, u});
                pair[dv > 0].edges.push_back({v, w});
                cut.insert(cut.begin() + i + 1, w);
                ++i;
                continue;
            }
        }
        pair[du + dv > 0].edges.push_back({v, u});
    }
}

FloorCut FloorGrid::cut(std::span<const glm::vec2> contour)
{
    const auto polygon = alignToGrid(contour);
    FloorCut result;
    for (std::size_t i = 0; i < polygon.size(); ++i)
    {
        result.sides.push_back(result.boundary.size());
        segment(polygon[i], polygon[(i + 1) % polygon.size()], result.boundary);
    }
    result.sides.push_back(result.boundary.size());
    coverInside(polygon);
    return result;
}

std::vector<glm::vec2> FloorGrid::alignToGrid(std::span<const glm::vec2> contour) const
{
    std::vector<glm::vec2> polygon;
    polygon.reserve(contour.size());
    for (std::size_t i = 0; i < contour.size(); ++i)
    {
        auto p = contour[i];
        const auto before = contour[(i + contour.size() - 1) % contour.size()] - p,
                   after = contour[(i + 1) % contour.size()] - p;
        for (int axis = 0; axis < 2; ++axis)
        {
            const auto& lines = axis ? ys_ : xs_;
            p[axis] = snapToLine(p[axis], lines, 1.e-5f);
            // A corner that only touches a grid line must not split just one side of a grid edge.
            if (before[axis] * after[axis] > 0 && p[axis] == lines[index(lines, p[axis])])
                p[axis] += before[axis] > 0 ? 1.e-5f : -1.e-5f;
        }
        polygon.push_back(p);
    }
    return polygon;
}

void FloorGrid::coverInside(std::span<const glm::vec2> polygon)
{
    glm::vec2 low = polygon.front(), high = low;
    for (const auto p : polygon)
    {
        low = glm::min(low, p);
        high = glm::max(high, p);
    }
    for (auto y = index(ys_, low.y); y <= index(ys_, high.y); ++y)
        for (auto x = index(xs_, low.x); x <= index(xs_, high.x); ++x)
        {
            const glm::vec2 lo{xs_[x], ys_[y]}, hi{xs_[x + 1], ys_[y + 1]};
            for (int q = 0; q < 2; ++q)
            {
                auto& cell = at(x, y)[q];
                // A cell crossed by the boundary is cut by its edges instead.
                if (!cell.edges.empty())
                    continue;
                const auto third = q ? glm::vec2(lo.x, hi.y) : glm::vec2(hi.x, lo.y);
                cell.covered |= contourContains(polygon, (lo + hi + third) / 3.f);
            }
        }
}

void FloorGrid::fill(MeshBuilder& mesh)
{
    for (std::size_t y = 0; y + 1 < ys_.size(); ++y)
        for (std::size_t x = 0; x + 1 < xs_.size(); ++x)
        {
            fillCell(mesh, at(x, y)[0], {xs_[x], ys_[y]}, {xs_[x + 1], ys_[y + 1]});
            fillCell(mesh, at(x, y)[1], {xs_[x + 1], ys_[y + 1]}, {xs_[x], ys_[y]});
        }
}
} // namespace vt
