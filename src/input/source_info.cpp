#include "input/source_info.h"
#include <array>
#include <cstddef>

namespace vt
{
namespace
{
constexpr const char* padBindings = "West (Square / X): hop. South (Cross / A): neutral. R1/RB: zoom in. "
                                    "L1/LB: zoom out. Start / Options: menu.";

// In the order of InputSource.
constexpr std::array sources{
    SourceInfo{"Device motion", "Tilt your device", "Tap Menu or Neutral on screen."},
    SourceInfo{"Controller motion", "Tilt your controller", padBindings},
    SourceInfo{"Controller stick", "Tilt with the stick", padBindings},
    SourceInfo{"Mouse (right-drag)", "Right-drag to tilt", "Left-click the field to hop. Wheel: zoom."},
    SourceInfo{"Keyboard (WASD / arrows)", "Hold WASD or the arrow keys",
               "Space: hop. C: neutral. E / R: zoom in / out. Esc: menu. Q: quit."}};
static_assert(sources.size() == static_cast<std::size_t>(InputSource::Count));
} // namespace

const SourceInfo& sourceInfo(InputSource source)
{
    return sources.at(static_cast<std::size_t>(source));
}
} // namespace vt
