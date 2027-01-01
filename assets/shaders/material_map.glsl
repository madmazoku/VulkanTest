#ifndef VULKANTEST_MATERIAL_MAP_GLSL
#define VULKANTEST_MATERIAL_MAP_GLSL

#include "board_bindings.glsl"

// The second plane of the same storage buffer contains the actual wall materials.
int wallMaterial(vec2 point) {
    ivec2 size = scene.materialMapSize;
    ivec2 node = ivec2(round(clamp(point / scene.boardSize + 0.5, 0.0, 1.0) * vec2(size - 1)));
    return int(materialMap.nodes[size.x * size.y + node.y * size.x + node.x]);
}

// Materials of the floor. Read the nodes in the same way as MaterialMap::at.
struct FloorMaterial {
    int id;
    int neighbor; // Behind the nearest border, or the same material when it is far away.
    float depth;  // Distance to that border in metres, up to materialReach.
};

FloorMaterial floorMaterial(vec2 point) {
    ivec2 size = scene.materialMapSize;
    vec2 grid = clamp(point / scene.boardSize + 0.5, 0.0, 1.0) * vec2(size - 1);
    ivec2 cell = min(ivec2(grid), size - 2);
    vec2 f = grid - vec2(cell);
    int node = cell.y * size.x + cell.x;
    uvec4 corners = uvec4(materialMap.nodes[node], materialMap.nodes[node + 1],
                          materialMap.nodes[node + size.x], materialMap.nodes[node + size.x + 1]);
    ivec4 ids = ivec4(corners & 255u);
    vec4 depths = vec4(corners >> 16) / 65535.0 * materialReach;
    vec4 weighted = depths * vec4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
    if (all(equal(ids, ids.xxxx))) {
        // Take the neighbour of the corner nearest to a border.
        float nearest = min(min(depths.x, depths.y), min(depths.z, depths.w));
        uint corner = depths.x == nearest ? corners.x : depths.y == nearest ? corners.y
                    : depths.z == nearest ? corners.z : corners.w;
        return FloorMaterial(ids.x, int((corner >> 8) & 255u), dot(weighted, vec4(1.0)));
    }
    // Between two materials the border is where their weighted depths are equal.
    vec4 shares;
    for (int i = 0; i < 4; ++i) shares[i] = dot(weighted, vec4(equal(ids, ivec4(ids[i]))));
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (shares[i] > shares[best]) best = i;
    FloorMaterial result = FloorMaterial(ids[best], ids[best], 0.0);
    float second = -1.0;
    for (int i = 0; i < 4; ++i)
        if (ids[i] != result.id && shares[i] > second) {
            second = shares[i];
            result.neighbor = ids[i];
        }
    result.depth = shares[best] - second;
    return result;
}

#endif
