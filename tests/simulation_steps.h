#pragma once
#include "play/simulation.h"
namespace vt::checks
{
inline void steps(BoardSimulation& simulation, int count, glm::vec2 tilt = {}, float degrees = 25)
{
    for (int i = 0; i < count; ++i)
        simulation.step({tilt, degrees});
}
} // namespace vt::checks
