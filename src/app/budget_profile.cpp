#include "app/budget_profile.h"
#include "app/game_session.h"
#include "level/altar.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <iterator>
#include <optional>

namespace vt
{
namespace
{
// The GPU clock settles at the start of a view. The results of the last frames may belong to the next one.
constexpr unsigned warmup = 40, tail = 4;
constexpr float frameSeconds = 1 / 60.f;

struct RouteView
{
    std::optional<glm::vec2> center; // Empty for the start altar.
    glm::vec2 travel{0};             // How far the ball moves to both sides.
    glm::vec2 tiltDirection{0};
    float zoom = 1.25f;
    bool wallTilt = false; // The other camera than in the rest of the route.
};

constexpr float diagonal = .70710678f;
const RouteView route[] = {
    {},                                                                         // At rest.
    {.center = glm::vec2(-9, 1), .travel = {0, .40f}, .tiltDirection = {1, 0}}, // Along a wall.
    {.center = glm::vec2(-6.46f, -13.67f),
     .travel = {0, .035f},
     .tiltDirection = {0, 1},
     .zoom = 1.9f}, // By a pit.
    {.center = glm::vec2(12.36f, -13.30f),
     .travel = {0, .12f},
     .tiltDirection = {diagonal, diagonal},
     .zoom = 1.9f,
     .wallTilt = true}, // At a joint of walls.
};

// Phones and desktops show the maze with the camera that suits them.
CameraMode cameraFor(const RouteView& view)
{
#ifdef __ANDROID__
    return view.wallTilt ? CameraMode::TiltBoard : CameraMode::BehindGlass;
#else
    return view.wallTilt ? CameraMode::BehindGlass : CameraMode::TiltBoard;
#endif
}

float mean(const std::vector<float>& values)
{
    float sum = 0;
    for (const float value : values)
        sum += value;
    return values.empty() ? 0 : sum / float(values.size());
}

float percentile95(std::vector<float> values)
{
    if (values.empty())
        return 0;
    std::ranges::sort(values);
    return values[(values.size() * 95 + 99) / 100 - 1];
}
} // namespace

unsigned BudgetProfile::viewCount()
{
    return static_cast<unsigned>(std::size(route));
}

void BudgetProfile::simulate(GameSession& session) const
{
    constexpr unsigned steps = BoardSimulation::ticksPerSecond / 60;
    for (unsigned i = 0; i < steps; ++i)
    {
        const float tick = float(frame_ * steps + i);
        session.step(
            {.tilt = {.65f * std::sin(tick * .012f), .55f * std::cos(tick * .008f)}, .maxAngleDegrees = 25});
    }
    session.hold();
}

void BudgetProfile::pose(WorldFrame& visible, BoardView& view, const GameSession& session) const
{
    const auto& shown = route[std::min(frame_ / framesPerView, viewCount() - 1)];
    const float phase = float(frame_ % framesPerView) / float(framesPerView);
    const auto& layout = session.level().layout;
    const glm::vec2 center = shown.center.value_or(startPlace(layout).center) +
                             shown.travel * std::sin(phase * glm::two_pi<float>());
    visible.ball.position = {center, session.simulation().mesh()->floorHeight(center) + ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.riseAboveSupport = 0;
    visible.fall.reset();
    visible.tiltRadians = glm::radians(25.f) * shown.tiltDirection;
    view.mode = cameraFor(shown);
    view.zoom = shown.zoom;
    view.viewingTilt = visible.tiltRadians;
    view.ambientSeconds = 3 + float(frame_ % framesPerView) * frameSeconds;
}

void BudgetProfile::presented(std::uint64_t nowNs)
{
    if (lastPresentNs_)
        intervals_.push_back({frame_, float(double(nowNs - lastPresentNs_) * 1.e-6)});
    lastPresentNs_ = nowNs;
    ++frame_;
}

void BudgetProfile::add(std::span<const GpuTimes> times)
{
    gpu_.insert(gpu_.end(), times.begin(), times.end());
}

std::vector<std::string> BudgetProfile::report() const
{
    std::vector<std::string> lines;
    for (unsigned view = 0; view < viewCount(); ++view)
        lines.push_back(line("view " + std::to_string(view), view, view + 1));
    lines.push_back(line("all", 0, viewCount()));
    return lines;
}

std::string BudgetProfile::line(const std::string& name, unsigned firstView, unsigned endView) const
{
    const auto counts = [&](unsigned frame)
    {
        const unsigned view = frame / framesPerView, index = frame % framesPerView;
        return view >= firstView && view < endView && index >= warmup && index < framesPerView - tail;
    };
    std::vector<float> intervals, prepare, scene, bloom, output, total;
    for (const auto& interval : intervals_)
        if (counts(interval.frame))
            intervals.push_back(interval.milliseconds);
    for (const auto& times : gpu_)
        if (counts(times.frame))
        {
            prepare.push_back(times.prepare);
            scene.push_back(times.scene);
            bloom.push_back(times.bloom);
            output.push_back(times.output);
            total.push_back(times.total());
        }
    char text[256];
    std::snprintf(text, sizeof(text),
                  "Budget %s: gpu=%.3f p95=%.3f prepare=%.3f scene=%.3f bloom=%.3f output=%.3f "
                  "interval=%.3f interval_p95=%.3f ms, %zu frames",
                  name.c_str(), mean(total), percentile95(total), mean(prepare), mean(scene), mean(bloom),
                  mean(output), mean(intervals), percentile95(intervals), total.size());
    return text;
}
} // namespace vt
