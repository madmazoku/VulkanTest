#include "app/budget_profile.h"
#include "app/game_session.h"
#include "app_checks.h"
#include "generator/random_level.h"

namespace vt::checks
{
namespace
{
constexpr std::uint64_t millisecond = 1'000'000;

bool contains(const std::string& text, const char* part)
{
    return text.find(part) != std::string::npos;
}
} // namespace

void budgetProfileChecks()
{
    const GameSession session(makeRandomLevel(BudgetProfile::seed));
    BudgetProfile profile;
    bool onFloor = true;
    std::uint64_t now = millisecond;
    while (!profile.finished())
    {
        const unsigned index = profile.frame() % BudgetProfile::framesPerView;
        const unsigned view = profile.frame() / BudgetProfile::framesPerView;
        if (index % 60 == 0)
        {
            WorldFrame visible = session.interpolated();
            BoardView camera;
            profile.pose(visible, camera, session);
            onFloor &=
                session.simulation().mesh()->floorHeightAt(glm::vec2(visible.ball.position)).has_value();
        }
        // The frames around a change of the view must not reach the report.
        const bool settled = index >= 40 && index < BudgetProfile::framesPerView - 4;
        const GpuTimes times[] = {{profile.frame(), .25f, settled ? float(view + 1) : 100.f, .5f, .25f}};
        profile.add(times);
        now += settled ? 10 * millisecond : 90 * millisecond;
        profile.presented(now);
    }
    expect(onFloor, "the route stays on the floor of its maze");

    const auto report = profile.report();
    expectEqual(report.size(), std::size_t(BudgetProfile::viewCount() + 1),
                "one line per view and a summary");
    expect(contains(report.front(), "Budget view 0: gpu=2.000 p95=2.000 prepare=0.250 scene=1.000"),
           "a view has its own times");
    expect(contains(report.back(), "Budget all: gpu=3.500 p95=5.000") &&
               contains(report.back(), "interval=10.000 interval_p95=10.000 ms, 784 frames"),
           "the summary leaves out the changes of the view");
}
} // namespace vt::checks
