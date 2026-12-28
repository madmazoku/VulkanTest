#ifndef VULKANTEST_ALTAR_COLORS_H
#define VULKANTEST_ALTAR_COLORS_H

// Every color of the altars, in sRGB. Shared by the renderer, the HUD and GLSL.
#ifdef __cplusplus
#include <glm/vec3.hpp>
#define SHARED_CONST inline constexpr
namespace vt::gpu
{
using glm::vec3;
#else
#define SHARED_CONST const
#endif

// Arrows, runes and light columns.
SHARED_CONST vec3 startColor = vec3(0.18f, 0.58f, 1.00f);
SHARED_CONST vec3 goalColor = vec3(1.00f, 0.77f, 0.29f);
SHARED_CONST vec3 finishedGoalColor = vec3(0.65f, 1.00f, 0.45f);
SHARED_CONST vec3 checkpointColor = vec3(0.69f, 0.51f, 1.00f);
SHARED_CONST vec3 activeCheckpointColor = vec3(0.58f, 0.95f, 1.00f); // The ball respawns here.

// Runes before the ball has lit them.
SHARED_CONST vec3 waitingGoalRuneColor = vec3(0.95f, 0.70f, 0.24f);
SHARED_CONST vec3 visitedRuneColor = vec3(0.72f, 0.48f, 1.00f);

// Gems vary between two shades and glow while the ball is in the capture zone.
SHARED_CONST vec3 startGemDark = vec3(0.08f, 0.34f, 0.72f);
SHARED_CONST vec3 startGemBright = vec3(0.24f, 0.62f, 0.98f);
SHARED_CONST vec3 goalGemDark = vec3(0.50f, 0.21f, 0.04f);
SHARED_CONST vec3 goalGemBright = vec3(0.80f, 0.49f, 0.12f);
SHARED_CONST vec3 goalGemGlow = vec3(1.00f, 0.72f, 0.20f);
SHARED_CONST vec3 checkpointGemDark = vec3(0.28f, 0.14f, 0.47f);
SHARED_CONST vec3 checkpointGemBright = vec3(0.51f, 0.34f, 0.74f);
SHARED_CONST vec3 checkpointGemGlow = vec3(0.76f, 0.54f, 1.00f);

#ifdef __cplusplus
} // namespace vt::gpu
#endif
#undef SHARED_CONST
#endif
