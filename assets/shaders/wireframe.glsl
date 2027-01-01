#ifndef VULKANTEST_WIREFRAME_GLSL
#define VULKANTEST_WIREFRAME_GLSL

#include "board_bindings.glsl"
#include "board_inputs.glsl"

// Screen-linear barycentrics divided by their gradients give perpendicular
// distances in pixels, independent of camera tilt or triangle orientation.
vec2 wireCoverage() {
    vec3 b = vec3(triangleCoord, 1.0 - triangleCoord.x - triangleCoord.y);
    vec3 dx = dFdx(b), dy = dFdy(b);
    vec3 altitude = inversesqrt(max(dx * dx + dy * dy, vec3(1e-16)));
    vec3 d = b * altitude;
    float width = clamp(scene.framebufferSize.y / 1250.0, 0.90, 1.60);
    float edge = min(d.x, min(d.y, d.z)) / width;
    // Fade subpixel slivers so dense bevels keep their texture.
    float shortest = min(altitude.x, min(altitude.y, altitude.z)) / width;
    float strength = mix(0.09, 0.86, smoothstep(0.65, 8.0, shortest));
    return strength * (1.0 - smoothstep(vec2(0.45, 0.05), vec2(1.65, 0.90), vec2(edge)));
}

vec3 drawWires(vec3 color, vec2 lines) {
    color = mix(color, vec3(0.002, 0.008, 0.016), 0.78 * lines.x);
    return mix(color, vec3(0.20, 0.94, 1.0), 0.93 * lines.y);
}

#endif
