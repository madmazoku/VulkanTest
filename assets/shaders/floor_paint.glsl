#ifndef VULKANTEST_FLOOR_PAINT_GLSL
#define VULKANTEST_FLOOR_PAINT_GLSL

#include "material_map.glsl"
#include "diffuse_source.glsl"
#include "altar.glsl"

// Which materials meet at a point of the floor, and how far their covers reach into each other.
struct FloorBlend {
    float edge;  // From -1 on the lawn to 1 on gravel.
    float plain; // Share of the plain cover.
    vec3 plainColor;
    float plainCoarseness;
    MaterialLook lawn;   // Only where the edge is below 1.
    MaterialLook gravel; // Only where pebbles can reach this point.
    bool pebbles;        // They can.
};

// Share of a target cover across the blend between two neighboring materials.
float coverWeight(int here, int beyond, int target, float own) {
    return (here == target ? own : 0.0) + (beyond == target ? 1.0 - own : 0.0);
}

FloorBlend floorBlend(vec2 point) {
    FloorMaterial place = floorMaterial(point);
    MaterialLook here = materials.looks[place.id], beyond = materials.looks[place.neighbor];
    float depth = min(place.depth / scene.gravelRadius, 1.0);
    bool gravelHere = here.cover == coverGravel, gravelBeyond = beyond.cover == coverGravel;
    FloorBlend blend;
    // Lawn and gravel are one layer. Next to a plain floor it belongs to the other material alone.
    blend.edge = gravelHere ? (beyond.cover == coverLawn ? depth : 1.0)
        : gravelBeyond ? (here.cover == coverLawn ? -depth : 1.0) : -1.0;
    float own = 0.5 + 0.5 * depth;
    blend.plain = coverWeight(here.cover, beyond.cover, coverPlain, own);
    float share = here.cover != coverPlain ? 0.0 : beyond.cover != coverPlain ? 1.0 : own;
    blend.plainColor = mix(beyond.color, here.color, share);
    blend.plainCoarseness = mix(beyond.coarseness, here.coarseness, share);
    blend.lawn = here.cover == coverLawn ? here : beyond;
    blend.gravel = gravelHere ? here : beyond;
    blend.pebbles = gravelHere || gravelBeyond;
    return blend;
}

// Finish of the floor, also carried over the lip of a pit and up the bank at the foot of a wall.
// Apply the same priorities as BoardMesh::materialAt. Altars are drawn on the open floor only.
SurfacePaint floorPaint(vec2 point, bool openFloor, mat2 grad, bool detail, vec3 surfaceNormal,
                        vec3 viewDir, out vec3 emission) {
    emission = vec3(0.0);
    FloorBlend blend = floorBlend(point);
    // Blend soil at the fragment. Choose each whole stone at its fixed centre.
    bool keepStone = false;
    vec2 center = point, soilSlope = vec2(0);
    if (detail && blend.pebbles) {
        center = stoneCenter(point, soilSlope);
        MaterialLook stone = materials.looks[floorMaterial(center).id];
        keepStone = stone.cover == coverGravel;
        if (keepStone) blend.gravel = stone;
    }
    // Build the altar on the terrain itself. A single outline governs all floor
    // materials and the reflected-light pass.
    int site = openFloor ? altarAt(point) : -1;
    float coverage = 0.0, shade = 1.0;
    SurfacePaint slab;
    if (site >= 0) {
        float radius = scene.altars[site].radius;
        vec2 p = (point - scene.altars[site].center) / radius;
        AltarDesign design = altarDesign(site);
        float d = altarEdge(design, p);
        float relief = altarRelief(design, p);
        float footprint = max(length(grad[0]), length(grad[1])) / radius;
        float aa = clamp(footprint, 0.006, 0.08);
        float jointShade = 1.0;
        if (detail && d > -0.10) {
            p = carvingHit(design, p, relief, footprint, surfaceNormal, viewDir, jointShade);
            d = altarEdge(design, p);
        }
        coverage = smoothstep(-aa, aa, d);
        if (coverage > 0.0) {
            bool mosaic = site == goalSite && scene.cupRadius > 0.0 && length(p) * radius < scene.cupRadius;
            slab = altarStone(site, design, p, grad / radius, relief, footprint, mosaic, detail, emission);
            slab.color *= jointShade;
            if (coverage >= 1.0) return slab;
            emission *= coverage;
        }
        if (d > -0.22) shade = altarShade(design, p, d, relief);
    }
    if (detail && keepStone) {
        // The blurred footprint includes curved ends and the frame. A centre in
        // the wall's margin leaves bare soil across the whole pebble and its shadow.
        keepStone = textureLod(contactMap, boardUV(center), 0.0).r < 0.16 && clearOfAltar(center);
    }
    SurfacePaint ground = SurfacePaint(blend.plainColor, vec2(0), groundRoughness(blend.plainCoarseness), 0.0, 0.0);
    if (blend.plain < 1.0) {
        SurfacePaint cover = gardenPaint(point, blend.edge, grad, detail, keepStone, blend.lawn, blend.gravel,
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

#endif
