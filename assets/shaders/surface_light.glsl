// Direct, room, reflected and lava light on one BoardFinish. `n` is the smooth board-space normal.
vec3 lightFinish(BoardFinish finish, Fragment f, vec3 n, bool ball, bool wall, float shaftBlocked) {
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
