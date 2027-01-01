#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_bindings.glsl"
#include "color_space.glsl"
#include "optical_material.glsl"
#include "diffuse_source.glsl"
#include "ball.glsl"

layout(location = 0) out vec4 pixel;
const float pi = 3.14159265;

void main() {
    pixel = vec4(0.0);
    // Pure gold scatters nothing.
    if (scene.ballVisible == 0 || scene.ballGold >= 1.0) return;

    // Each texel looks at the sphere from one board-space direction. The
    // slices sample R/d from 0 (distant disk) to 1 (contact point).
    vec2 size = scene.ballLightSize;
    float slice = floor(gl_FragCoord.y / size.y);
    float ratio = slice / float(ballLightSlices - 1);
    float lon = 2.0 * pi * gl_FragCoord.x / size.x;
    float lat = pi * ((gl_FragCoord.y - slice * size.y - 0.5) / (size.y - 1.0) - 0.5);
    vec3 axis = vec3(cos(lon) * cos(lat), sin(lon) * cos(lat), sin(lat));
    vec3 east = vec3(-sin(lon), cos(lon), 0.0);
    vec3 north = cross(axis, east);

    // Equal-area samples of the projected disk. At radial fraction r the
    // surface polar angle is asin(r) - asin(r * R/d) by the sine rule.
    const int samples = 48;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < samples; ++i) {
        float r2 = (float(i) + 0.5) / float(samples);
        float c = sqrt((1.0 - r2) * (1.0 - r2 * ratio * ratio)) + r2 * ratio;
        float a = 2.39996323 * float(i); // Golden angle.
        vec3 n = axis * c + (east * cos(a) + north * sin(a)) * sqrt(max(0.0, 1.0 - c * c));
        vec3 p = scene.ballCenter + ballRadius * n;
        // The samples are far apart, so read a blurred map.
        BallSurface surface = ballSurface(mat3(scene.boardToBall) * n, 4.0);
        vec3 paint = surface.color * (1.0 - surface.metallic);
        vec4 field = textureLod(contactMap, boardUV(p.xy), 0.0);
        sum += diffuseSource(p, n, paint, ballContact(p, n, field));
    }
    // Square-root encoding preserves precision in dark wood with an RGBA8 target.
    pixel = vec4(sqrt(sum / float(samples)), 1.0);
}
