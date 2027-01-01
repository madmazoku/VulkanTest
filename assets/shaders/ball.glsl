#ifndef VULKANTEST_BALL_GLSL
#define VULKANTEST_BALL_GLSL

#include "board_bindings.glsl"
#include "color_space.glsl"

// The ball: wood that chars and turns into engraved gold as scene.ballGold grows: a web of veins, scales that
// grow from it, then the scales melt into the engraving. Baked by tools/bake_ball.py.
struct BallSurface {
    vec3 color;
    float roughness;
    float metallic;
    float height; // In ball radii.
};

// The direction is in the space of the rolling ball.
BallSurface ballSurface(vec3 direction, float lod) {
    if (scene.ballGold < 0.0) return BallSurface(scene.ballColor, scene.ballRoughness, scene.ballMetallic, 0.0);
    // Each layer shows one half of the ball in an equal-area projection, with a margin for the filter.
    vec2 p = direction.xy * sqrt(2.0 / (1.0 + abs(direction.z)));
    int layer = direction.z < 0.0 ? ballLayer + 1 : ballLayer;
    vec2 uv = p / ballMapSpan + 0.5;
    vec4 map = textureLod(garden, vec3(uv, layer), lod);
    vec4 growth = textureLod(garden, vec3(uv, ballLayer + 2), lod);
    vec2 scales = direction.z < 0.0 ? growth.ba : growth.rg;

    float gold = smoothstep(-0.01, 0.01, scene.ballGold - map.r);
    float melted = smoothstep(-0.04, 0.04, scene.ballGold - scales.r);
    float engraving = mix(scales.g, map.g, melted);
    float patina = mix(0.9 * (1.0 - scales.g) * (1.0 - scales.g), map.a, melted);
    // The wood chars a little before the gold comes through. A ball without gold has no char.
    float burnt = smoothstep(-0.14, -0.03, scene.ballGold - map.r) * min(1.0, 20.0 * scene.ballGold);
    vec3 wood = mix(linearRgb(vec3(0.31, 0.16, 0.08)), linearRgb(vec3(0.84, 0.65, 0.42)), map.b);
    wood = mix(wood, (0.6 + 0.8 * map.b) * linearRgb(vec3(0.085, 0.065, 0.055)), burnt);
    vec3 metal = mix(linearRgb(vec3(0.98, 0.76, 0.34)), linearRgb(vec3(0.33, 0.21, 0.09)), 0.9 * patina);
    // The gold lies on the wood as a thin plate with a visible edge.
    return BallSurface(mix(wood, metal, gold), mix(0.55 + 0.30 * burnt, 0.34 + 0.30 * patina, gold), gold,
                       mix(0.006 * (map.b - burnt), 0.0105 + 0.033 * engraving, gold));
}

// The normal with the engraving, in the space of the ball.
vec3 ballNormal(vec3 n, float height, float reach, float lod) {
    if (scene.ballGold < 0.0) return n;
    vec3 u = normalize(abs(n.z) < 0.8 ? vec3(n.y, -n.x, 0.0) : vec3(0.0, n.z, -n.y));
    vec3 v = cross(n, u);
    float du = ballSurface(normalize(n + reach * u), lod).height - height;
    float dv = ballSurface(normalize(n + reach * v), lod).height - height;
    return normalize(n - (du * u + dv * v) / reach);
}

#endif
