#ifndef VULKANTEST_SURFACE_LIGHT_GLSL
#define VULKANTEST_SURFACE_LIGHT_GLSL

#include "board_surface.glsl"
#include "lava_light.glsl"
#include "shadow_filter.glsl"

const int receiverFloor = 0;
const int receiverWall = 1;
const int receiverBall = 2;

// Direct, room, reflected and lava light on one BoardFinish. `n` is the smooth board-space normal.
vec3 lightFinish(BoardFinish finish, Fragment f, vec3 n, int receiver, float shaftBlocked) {
    bool ball = receiver == receiverBall;
    bool wall = receiver == receiverWall;
    float visible = dot(f.smoothNormal, f.light) > 0.0 ? lightVisibility(finish.receiver, f.smoothNormal) : 0.0;
    IndirectLight indirect = reflectedLight(localPosition, n, ball, wall);
    if (shaftBlocked > 0.0)
        indirect.occlusion = combineOcclusion(indirect.occlusion, shaftBlocked);
    indirect.occlusion = combineOcclusion(indirect.occlusion, 1.0 - finish.plants.transmission.y);
    indirect.occlusion = combineOcclusion(indirect.occlusion, 1.0 - finish.wallShading.x);
    float direct = visible * finish.plants.transmission.x * finish.wallShading.y;
    vec3 color = shade(finish.material, finish.fillNormal, finish.normal, f.light, f.eye, direct, indirect);
    mat3 toBoard = mat3(scene.worldToBoard);
    return color + lavaLight(localPosition, n, toBoard * finish.normal, toBoard * f.eye, finish.material, ball);
}

#endif
