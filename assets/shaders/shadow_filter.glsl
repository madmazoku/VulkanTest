#ifndef VULKANTEST_SHADOW_FILTER_GLSL
#define VULKANTEST_SHADOW_FILTER_GLSL

#include "board_bindings.glsl"

// A shifted 1:3:4:3:1 kernel spans six texel centers. Combine each pair in one linear lookup.
void shadowKernel(float phase, out vec3 offsets, out vec3 weights) {
    if (scene.linearShadows != 0) {
        vec3 pairs = vec3(4.0 - 3.0 * phase, 7.0, 1.0 + 3.0 * phase);
        offsets = vec3(-2.0, 0.0, 2.0) + vec3(3.0 - 2.0 * phase, 3.0 + phase, phase) / pairs - phase;
        weights = pairs / 12.0;
    } else {
        // Nearest-only depth samplers need continuous weights at the three nearest centers.
        float center = floor(phase + 0.5);
        float f = phase - center;
        offsets = vec3(-1.0, 0.0, 1.0) - f;
        weights = vec3(0.5 * (0.5 - f) * (0.5 - f), 0.75 - f * f, 0.5 * (0.5 + f) * (0.5 + f));
    }
}

float lightVisibility(vec3 receiver, vec3 normal) {
    vec3 origin = receiver + normal * (0.32 * scene.shadowTexelSize);
    vec3 projected = (scene.lightViewProjection * vec4(origin, 1.0)).xyz;
    vec2 uv = projected.xy * 0.5 + 0.5;
    vec2 size = vec2(textureSize(shadowMap, 0));
    vec2 phase = fract(uv * size - 0.5);
    vec3 ox, oy, wx, wy;
    shadowKernel(phase.x, ox, wx);
    shadowKernel(phase.y, oy, wy);

    // Each lookup needs the depth of the receiving plane at its own offset.
    // Reusing the center depth makes an inclined floor shadow itself in diagonal bands.
    float facing = max(dot(normal, scene.lightDirection), 0.1);
    vec2 slope = (mat3(scene.lightViewProjection) * normal).xy * (scene.shadowSlopeScale / facing);
    float visible = 0.0;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) {
            vec2 offset = vec2(ox[x], oy[y]);
            float depth = projected.z + dot(offset, slope);
            visible += wx[x] * wy[y] * textureLod(shadowMap, vec3(uv + offset / size, depth), 0.0);
        }
    return visible;
}

#endif
