#pragma once

namespace vt
{
// The kind of a GameEvent. Add a constant together with the class of a new event.
enum class EventType
{
    BallImpact,
    BallLanded,
    BallLost,
    BallRespawned,
    CheckpointCaptured,
    RunFinished
};
} // namespace vt
