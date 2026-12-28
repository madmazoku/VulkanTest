#include "app/board_zoom.h"
#include "app_checks.h"

namespace vt::checks
{
void boardZoomChecks()
{
    BoardZoom zoom;
    zoom.fit(0, 0);
    zoom.fit(720, 1280);
    expectNear({{zoom.value(), defaultBoardZoom(720, 1280)}}, "The board fits the first visible viewport");
    zoom.change(-.1f);
    const float chosen = zoom.value();
    zoom.fit(1280, 720);
    expectNear({{zoom.value(), chosen}}, "Turning the screen keeps the zoom of the player");
    zoom.change(10);
    expectNear({{zoom.value(), maxBoardZoom}}, "The zoom stops at the closest view");
    zoom.change(-10);
    expectNear({{zoom.value(), minBoardZoom}}, "The zoom stops at the widest view");

    zoom.change(1 - minBoardZoom);
    const auto spread = [&]
    {
        zoom.pinch().down(1, 1, {0, 0}, true);
        zoom.pinch().down(1, 2, {100, 0}, true);
        zoom.pinch().move(1, 2, {150, 0});
    };
    spread();
    expectNear({{zoom.takePinch(), .5}, {zoom.takePinch(), 0}},
               "Spreading the fingers by half adds half once");
    zoom.endPinch();
    spread();
    zoom.refit();
    expectNear({{zoom.takePinch(), 0}}, "A new board forgets the gesture");
    zoom.fit(1280, 720);
    expectNear({{zoom.value(), defaultBoardZoom(1280, 720)}}, "A new board returns to the default zoom");
}
} // namespace vt::checks
