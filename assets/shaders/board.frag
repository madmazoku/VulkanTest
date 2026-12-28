#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"
#include "color_space.glsl"

layout(location = 0) in vec3 localPosition;
layout(location = 1) in vec3 localDirection;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in float vertexOpacity;
layout(location = 5) in vec2 materialPoint;
layout(location = 6) noperspective in vec2 triangleCoord;
layout(location = 0) out vec4 pixel;

// Each file uses the inputs above and the functions of the files before it.
#include "optical_material.glsl"
#include "diffuse_source.glsl"
#include "material_map.glsl"
#include "football.glsl"
#include "garden.glsl"
#include "masonry.glsl"
#include "shadow_filter.glsl"
#include "altar_parts.glsl"
#include "altar_start.glsl"
#include "altar_goal.glsl"
#include "altar_checkpoint.glsl"
#include "altar.glsl"
#include "lava_glow.glsl"
#include "night_sky.glsl"
#include "fog.glsl"
#include "floor_paint.glsl"
#include "indirect_light.glsl"
#include "lava_light.glsl"
#include "wireframe.glsl"
#include "board_surface.glsl"
#include "pit_surface.glsl"
#include "surface_light.glsl"
#include "beacon.glsl"

// Cracks of the lava and the haze above them, in the additive pass.
vec4 lavaGlow() {
    vec2 sight = sightAt(localPosition.xy);
    // The fog boundary can cross a quad. Take derivatives before any fragment exits.
    float aa = clamp(fwidth(materialPoint.x), 0.02, 0.5);
    if (sight.x + sight.y <= 0.0) return vec4(0.0);
    vec4 glow = crackLight(localPosition.xy, materialPoint, aa);
    return vec4(seenColor(glow.rgb, sight), glow.a);
}

vec3 litColor(Fragment f, bool ball, int surface, float cracks) {
    bool shaft = surface == surfaceHole;
    bool wall = surface == surfaceFrame || surface == surfaceInnerWall || surface == surfaceWallTop;
    float coating = 0.0;
    BoardFinish finish;
    if (ball) {
        finish = footballFinish(f);
    } else {
        coating = floorCoating(surface);
        finish = groundFinish(f, surface, coating);
    }
    if (wall) addMasonry(finish, f, coating);
    if (shaft) addShaftRock(finish, coating, cracks);
    vec3 n = ball ? normalize(localPosition - scene.ballCenter) : normalize(localDirection);
    float shaftBlocked = shaft ? shaftOcclusion(localPosition) * (1.0 - coating) : 0.0;
    vec3 color = lightFinish(finish, f, n, ball, wall, shaftBlocked);
    if (shaft && coating < 1.0) color += shaftUpwelling(coating);
    return color;
}

// Surfaces of the board and the ball. Alpha exposes direct visibility to the refraction pass.
vec4 opaqueColor(bool ball, int surface) {
    // The ball uses only ordinary depth occlusion.
    vec2 sight = vec2(1.0, 0.0);
    if (!ball) sight = sightAt(localPosition.xy);
    // Only draw-wide branches may precede screen derivatives. Fog can split a fragment quad.
    bool wire = scene.wireframe != 0;
    vec2 lines = wire ? wireCoverage() : vec2(0);
    mat2 groundGrad = mat2(dFdx(localPosition.xy), dFdy(localPosition.xy));
    float footprint = max(length(dFdx(localPosition)), length(dFdy(localPosition)));
    float cracks = 0.0;
    if (surface == surfaceHole)
        cracks = fissure((localPosition.xy + localPosition.z * vec2(0.38, 0.27)) * 3.0);
    // Keep depth even in the dark so a light column cannot shine through a wall.
    if (sight.x + sight.y <= 0.0) return vec4(nightSky(), 0.0);

    vec3 color;
    if (surface == surfaceLava) {
        color = lavaCrust();
    } else {
        Fragment f = Fragment(groundGrad, footprint, normalize(worldNormal),
                              normalize(scene.eye - worldPosition), normalize(scene.lightDirection));
        color = litColor(f, ball, surface, cracks);
    }
    if (wire) color = drawWires(color, lines);
    if (sight.x < 1.0)
        color = seenColor(color, sight) + nightSky() * (1.0 - sight.x - sight.y);
    return vec4(color, sight.x);
}

void main() {
    int mode = draw.mode;
    if (mode == drawSky) pixel = vec4(nightSky(), 0.0);
    else if (mode == drawLavaGlow) pixel = lavaGlow();
    else if (mode == drawBeacon) pixel = beacon();
    else pixel = opaqueColor(mode == drawFootball, draw.surface);
}
