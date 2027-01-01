#ifndef VULKANTEST_LAVA_GLOW_GLSL
#define VULKANTEST_LAVA_GLOW_GLSL

#include "board_bindings.glsl"

// All parts of the emission sample one travelling heat wave in board coordinates.
float lavaHeat(vec2 xy) {
    float t = scene.seconds;
    float wave = 0.68 * sin(t * 2.35 - dot(xy, vec2(5.2, 2.6)) + 0.65 * sin(2.1 * xy.y))
               + 0.32 * sin(t * 1.63 + dot(xy, vec2(-2.7, 4.4)));
    return smoothstep(-0.68, 0.68, wave);
}

float impactGlow(vec2 xy) {
    if (scene.lavaFlash <= 0.0) return 0.0;
    // The falling ball hides the contact point. Start a hot front at its
    // silhouette and let it spread across the crust as the center cools.
    float remaining = scene.lavaFlash;
    float d = distance(xy, scene.lavaImpact) / ballRadius;
    float front = 1.0 + 1.4 * (1.0 - remaining * remaining);
    float crest = exp2(-10.0 * (d - front) * (d - front));
    float pool = 1.0 - smoothstep(0.4, 2.8, d);
    return smoothstep(0.0, 0.8, remaining) * pool * (0.70 + 1.05 * crest);
}

#endif
