// The CPU bakes this field once per layout. BoardMesh::materialAt samples the same
// signed lattice, using the same coordinates, bilinear interpolation and zero contour.
layout(std430, set = 0, binding = floorPatternBinding) readonly buffer FloorPattern {
    float samples[floorPatternSide * floorPatternSide];
    vec4 gardenTransform;
    ivec4 gardenBounds;
    vec4 groups[];
} pattern;

float node(ivec2 p) {
    return pattern.samples[p.y * floorPatternSide + p.x];
}

float roughField(vec2 p) {
    vec2 grid = clamp(p / scene.boardSize + 0.5, 0.0, 1.0) * float(floorPatternSide - 1);
    ivec2 cell = min(ivec2(grid), ivec2(floorPatternSide - 2));
    vec2 f = grid - vec2(cell);
    return mix(mix(node(cell), node(cell + ivec2(1, 0)), f.x),
               mix(node(cell + ivec2(0, 1)), node(cell + ivec2(1)), f.x), f.y);
}

// Estimate the fraction of a step to the nearest zero crossing on either axis.
// Only an opposite sign within the planting margin can start a blend. This also
// handles a flat patch close to zero without spreading gravel over the lawn.
float gravelEdge(vec2 p) {
    float v = roughField(p);
    vec2 stepX = vec2(scene.gravelRadius, 0.0);
    vec4 nearby = vec4(roughField(p + stepX), roughField(p - stepX),
                       roughField(p + stepX.yx), roughField(p - stepX.yx));
    vec4 across = -sign(v) * nearby;
    float farSide = max(max(across.x, across.y), max(across.z, across.w));
    return farSide > 0.0 ? v / (abs(v) + farSide) : sign(v);
}
