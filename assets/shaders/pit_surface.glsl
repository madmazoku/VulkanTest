#ifndef VULKANTEST_PIT_SURFACE_GLSL
#define VULKANTEST_PIT_SURFACE_GLSL

#include "board_surface.glsl"
#include "lava_light.glsl"

// Fine fissures in the vertical shaft wall.
float fissure(vec2 p) {
    vec2 cell = floor(p), f = fract(p);
    float nearest = 8.0, second = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(x, y), id = cell + offset;
            vec2 jitter = fract(sin(vec2(dot(id, vec2(127.1, 311.7)), dot(id, vec2(269.5, 183.3)))) * 43758.5);
            vec2 delta = offset + 0.22 + 0.56 * jitter - f;
            float d = dot(delta, delta);
            second = min(second, max(nearest, d));
            nearest = min(nearest, d);
        }
    }
    float gap = second - nearest;
    return 1.0 - smoothstep(0.025, 0.045 + clamp(fwidth(gap), 0.015, 0.09), gap);
}

// Bare rock below the lip, with glowing veins near the lava.
void addShaftRock(inout BoardFinish finish, float coating, float cracks) {
    if (coating > 0.0)
        finish.material.baseColor = mix(materials.looks[draw.material].color, finish.material.baseColor, coating);
    float heat = lavaHeat(localPosition.xy);
    float flash = impactGlow(localPosition.xy);
    float depth = localPosition.z - scene.lavaLevel;
    // Only the fissures themselves glow. The rock receives light from the visible disk.
    float vein = cracks * (1.0 - coating) * (1.0 - smoothstep(0.0, veinHeight(flash), depth));
    finish.material.emission = vein * veinRadiance(heat, flash);
}

// Warm diffuse upwelling light from the molten pool onto the lower basalt shaft wall.
vec3 shaftUpwelling(float coating) {
    float depth = localPosition.z - scene.lavaLevel;
    float heat = lavaHeat(localPosition.xy);
    float flash = impactGlow(localPosition.xy);
    float up = 1.0 - smoothstep(0.0, 1.15, depth);
    return (1.0 - coating) * up * up *
           (vec3(0.42, 0.068, 0.008) * (0.35 + 0.65 * heat) +
            vec3(1.10, 0.24, 0.025) * flash);
}

// The crust only emits. No other light is added to it.
vec3 lavaCrust() {
    float heat = lavaHeat(localPosition.xy);
    float flash = impactGlow(localPosition.xy);
    return vec3(.006, .0013, .0017) + vec3(.003, .0005, .0002) * heat
         + vec3(.92, .035, .003) * flash + vec3(.10, .13, .01) * flash * flash;
}

#endif
