// Finish of the floor, also carried over the lip of a pit and up the bank at the foot of a wall.
// Apply the same priorities as BoardMesh::materialAt. Only a grass/gravel boundary is soft.
// Altars are drawn on the open floor only.
SurfacePaint floorPaint(vec2 point, bool openFloor, mat2 grad, bool detail, out vec3 emission) {
    emission = vec3(0.0);
    vec3 color = vec3(0.0); // Set by patches with a plain finish.
    // Blend soil at the fragment. Choose each whole stone at its fixed centre.
    float edge = -1.0;
    bool keepStone = false;
    vec2 center = point, soilSlope = vec2(0);
    if (detail) center = stoneCenter(point, soilSlope);
    float finish = distance(point, scene.altars[goalSite].center) < scene.cupRadius ? finishCup : finishSmooth;
    if (finish == finishSmooth && scene.floorPattern != 0) {
        edge = gravelEdge(point);
        keepStone = detail && roughField(center) > 0.0;
    }
    for (int i = 0; i < scene.materialRegions.length(); ++i) {
        MaterialRegion region = scene.materialRegions[i];
        if (region.radius <= 0.0) continue;
        bool rough = region.finish == finishRough;
        float inside = region.radius - distance(point, region.center);
        if (finish == finishSmooth && (rough || region.finish == finishSmooth)) {
            // Union a gravel disk or subtract a smooth disk. Last override wins.
            float d = inside / scene.gravelRadius;
            edge = rough ? max(edge, d) : min(edge, -d);
            edge = clamp(edge, -1.0, 1.0);
            if (detail && distance(center, region.center) <= region.radius) keepStone = rough;
        } else if (inside >= 0.0) {
            color = region.tint;
            finish = rough ? finishSmooth : region.finish;
            edge = rough ? 1.0 : -1.0;
            keepStone = rough;
        }
    }
    // Build the altar on the terrain itself. A single outline governs all floor
    // finishes and the reflected-light pass, even across authored gravel disks.
    int site = openFloor ? altarAt(point) : -1;
    float coverage = 0.0, shade = 1.0;
    SurfacePaint slab;
    if (site >= 0) {
        float radius = scene.altars[site].radius;
        vec2 p = (point - scene.altars[site].center) / radius;
        float d = altarEdge(site, p);
        float relief = altarRelief(site, p);
        float footprint = max(length(grad[0]), length(grad[1])) / radius;
        float aa = clamp(footprint, 0.006, 0.08);
        float jointShade = 1.0;
        if (detail && d > -0.10) {
            p = carvingHit(site, p, relief, footprint, jointShade);
            d = altarEdge(site, p);
        }
        coverage = smoothstep(-aa, aa, d);
        if (coverage > 0.0) {
            // The mosaic of the goal ends at the inner edge of its channel.
            bool cup = finish == finishCup &&
                       !(site == goalSite && length(p) >= goalChannelRadius - goalChannelHalfWidth);
            slab = altarStone(site, p, grad / radius, relief, footprint, cup, detail, emission);
            slab.color *= jointShade;
            if (coverage >= 1.0) return slab;
            emission *= coverage;
        }
        if (d > -0.22) shade = altarShade(site, p, d, relief);
    }
    if (detail && keepStone) {
        // The blurred footprint includes curved ends and the frame. A centre in
        // the wall's margin leaves bare soil across the whole pebble and its shadow.
        keepStone = textureLod(contactMap, boardUV(center), 0.0).r < 0.16 && clearOfAltar(center);
    }
    SurfacePaint ground = finish == finishPlain ? SurfacePaint(color, vec2(0), 0.65, 0.0, 0.0)
        : gardenPaint(point, edge, finish == finishCup, grad, detail, keepStone, soilSlope);
    ground.color *= shade;
    ground.lawn *= shade;
    if (coverage > 0.0) {
        ground.color = mix(ground.color, slab.color, coverage);
        ground.slope = mix(ground.slope, slab.slope, coverage);
        ground.roughness = mix(ground.roughness, slab.roughness, coverage);
        ground.lawn *= 1.0 - coverage;
    }
    return ground;
}

vec3 reliefColor(vec3 color, float z) {
    float elevation = clamp(z / scene.standardBallRadius, -1.0, 1.0);
    return color * (vec3(1.0) + vec3(0.17, 0.115, 0.052) * elevation);
}
