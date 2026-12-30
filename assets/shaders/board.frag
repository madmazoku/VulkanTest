#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"
#include "color_space.glsl"
#include "board_inputs.glsl"

// Surfaces, ball and sky. The glow of the lava and the beacons have small shaders of their own.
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

vec3 shadeFootball(Fragment f) {
    BoardFinish finish = footballFinish(f);
    vec3 n = normalize(localPosition - scene.ballCenter);
    return lightFinish(finish, f, n, receiverBall, 0.0);
}

vec3 shadeFloor(Fragment f) {
    BoardFinish finish = groundFinish(f, surfaceFloor, 1.0);
    return lightFinish(finish, f, normalize(localDirection), receiverFloor, 0.0);
}

vec3 shadePitShaft(Fragment f, float cracks) {
    float coating = floorCoating(surfaceHole);
    BoardFinish finish = groundFinish(f, surfaceHole, coating);
    addShaftRock(finish, coating, cracks);
    vec3 n = normalize(localDirection);
    float shaftBlocked = shaftOcclusion(localPosition) * (1.0 - coating);
    vec3 color = lightFinish(finish, f, n, receiverFloor, shaftBlocked);
    if (coating < 1.0)
        color += shaftUpwelling(coating);
    return color;
}

vec3 shadeWall(Fragment f, int surface) {
    float coating = floorCoating(surface);
    BoardFinish finish = groundFinish(f, surface, coating);
    addWallFinish(finish, f, coating);
    return lightFinish(finish, f, normalize(localDirection), receiverWall, 0.0);
}

vec3 shadeBoardSurface(Fragment f, int surface, float cracks) {
    if (surface == surfaceFloor)
        return shadeFloor(f);
    if (surface == surfaceHole)
        return shadePitShaft(f, cracks);
    return shadeWall(f, surface);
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
    if (!ball && surface == surfaceLava) {
        color = lavaCrust();
    } else {
        Fragment f = Fragment(groundGrad, footprint, normalize(worldNormal),
                              normalize(scene.eye - worldPosition), normalize(scene.lightDirection));
        color = ball ? shadeFootball(f) : shadeBoardSurface(f, surface, cracks);
    }
    if (wire) color = drawWires(color, lines);
    if (sight.x < 1.0)
        color = seenColor(color, sight) + nightSky() * (1.0 - sight.x - sight.y);
    return vec4(color, sight.x);
}

void main() {
    int mode = draw.mode;
    if (mode == drawSky) pixel = vec4(nightSky(), 0.0);
    else pixel = opaqueColor(mode == drawFootball, draw.surface);
}
