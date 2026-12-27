// Which materials meet at a point of the floor, and how far their covers reach into each other.
struct FloorBlend {
    float edge;  // From -1 on the lawn to 1 on gravel.
    float plain; // Share of the plain color.
    vec3 color;
    vec3 stoneTint;
    bool gravel; // Pebbles can reach this point.
};

FloorBlend floorBlend(vec2 point) {
    FloorMaterial place = floorMaterial(point);
    MaterialLook here = materials.looks[place.id], beyond = materials.looks[place.neighbor];
    float depth = min(place.depth / scene.gravelRadius, 1.0);
    bool gravel = here.cover == coverGravel, gravelBeyond = beyond.cover == coverGravel;
    // Lawn and gravel are one layer. Next to a plain floor it belongs to the other material alone.
    float edge = gravel ? (beyond.cover == coverLawn ? depth : 1.0)
        : gravelBeyond ? (here.cover == coverLawn ? -depth : 1.0) : -1.0;
    float own = 0.5 + 0.5 * depth;
    float plain = (here.cover == coverPlain ? own : 0.0) + (beyond.cover == coverPlain ? 1.0 - own : 0.0);
    vec3 color = here.cover != coverPlain ? beyond.color
        : beyond.cover != coverPlain ? here.color : mix(beyond.color, here.color, own);
    return FloorBlend(edge, plain, color, gravel ? here.color : beyond.color, gravel || gravelBeyond);
}

// Finish of the floor, also carried over the lip of a pit and up the bank at the foot of a wall.
// Apply the same priorities as BoardMesh::materialAt. Altars are drawn on the open floor only.
SurfacePaint floorPaint(vec2 point, bool openFloor, mat2 grad, bool detail, out vec3 emission) {
    emission = vec3(0.0);
    bool cup = distance(point, scene.altars[goalSite].center) < scene.cupRadius;
    FloorBlend blend = cup ? FloorBlend(-1.0, 0.0, vec3(0.0), vec3(1.0), false) : floorBlend(point);
    // Blend soil at the fragment. Choose each whole stone at its fixed centre.
    bool keepStone = false;
    vec2 center = point, soilSlope = vec2(0);
    if (detail && blend.gravel) {
        center = stoneCenter(point, soilSlope);
        MaterialLook stone = materials.looks[floorMaterial(center).id];
        keepStone = stone.cover == coverGravel;
        if (keepStone) blend.stoneTint = stone.color;
    }
    // Build the altar on the terrain itself. A single outline governs all floor
    // materials and the reflected-light pass.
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
            bool mosaic = cup && !(site == goalSite && length(p) >= goalChannelRadius - goalChannelHalfWidth);
            slab = altarStone(site, p, grad / radius, relief, footprint, mosaic, detail, emission);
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
    SurfacePaint ground = SurfacePaint(blend.color, vec2(0), 0.65, 0.0, 0.0);
    if (blend.plain < 1.0) {
        SurfacePaint cover = gardenPaint(point, blend.edge, cup, grad, detail, keepStone, blend.stoneTint,
                                         soilSlope);
        ground.color = mix(cover.color, ground.color, blend.plain);
        ground.slope = cover.slope * (1.0 - blend.plain);
        ground.roughness = mix(cover.roughness, ground.roughness, blend.plain);
        ground.lawn = cover.lawn * (1.0 - blend.plain);
        ground.pebble = cover.pebble * (1.0 - blend.plain);
    }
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
    float elevation = clamp(z / 0.4, -1.0, 1.0);
    return color * (vec3(1.0) + vec3(0.17, 0.115, 0.052) * elevation);
}
