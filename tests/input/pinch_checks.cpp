#include "input/pinch_zoom.h"
#include "input_checks.h"

namespace vt::checks
{
void pinchChecks()
{
    PinchZoom p;
    p.down(1, 10, {0, 0}, true);
    p.move(1, 10, {5, 0});
    expectNear({{p.takeFactor(), 1}}, "one finger cannot zoom");
    p.down(1, 11, {105, 0}, true);
    expectNear({{p.takeFactor(), 1}}, "second touch establishes a baseline without jumping");
    p.move(1, 11, {205, 0});
    expectNear({{p.takeFactor(), 2}, {p.takeFactor(), 1}}, "spread doubles zoom exactly once");
    p.move(1, 11, {105, 0});
    p.up(1, 11, false);
    expectNear({{p.takeFactor(), .5f}}, "completed inward gesture still delivers its final change");
    p.down(1, 12, {105, 0}, true);
    p.move(1, 12, {205, 0});
    expectNear({{p.takeFactor(), 1}}, "replacing a lifted finger requires a fresh gesture");
    p.reset();
    p.down(1, 1, {0, 0}, false);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    expectNear({{p.takeFactor(), 1}}, "gesture starting on UI cannot zoom");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(2, 2, {0, 100}, true);
    p.move(2, 2, {0, 200});
    expectNear({{p.takeFactor(), 1}}, "fingers on separate touchscreens cannot pair");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    p.down(1, 3, {0, 150}, true);
    p.up(1, 3, false);
    p.move(1, 2, {0, 300});
    expectNear({{p.takeFactor(), 1}}, "third finger cancels the sequence until all fingers lift");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    p.up(1, 1, true);
    expectNear({{p.takeFactor(), 1}}, "OS cancellation discards pending zoom");
    p.reset();
    p.move(1, 2, {0, 300});
    expectNear({{p.takeFactor(), 1}}, "focus/menu reset clears contacts");
}
} // namespace vt::checks
