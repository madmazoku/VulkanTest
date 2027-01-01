#ifndef VULKANTEST_MASONRY_GLSL
#define VULKANTEST_MASONRY_GLSL

#include "board_scene.glsl"

// A stone occupies a cell in a horizontal course, including the inside of the wall.
// Its section depends only on board XYZ. Side normals never select a texture chart.
struct Stone {
    float edge;        // Distance to the rounded mortar joint.
    vec3 inward;       // Board-space direction towards the interior of the stone.
    float tint;
};

const vec3 graniteAlbedo = vec3(0.132, 0.178, 0.230);
const vec3 fieldstoneAlbedo = vec3(0.53, 0.361, 0.225);

// Everything that differs between the two kinds of masonry. Lengths are in metres.
struct Masonry {
    bool squared;       // Blocks in regular courses instead of an irregular pattern.
    vec3 albedo;
    float courseHeight;
    vec3 waviness;      // How far the rock bends the joints.
    float cornerRadius; // Of a stone, across its joints.
    float chamfer;      // Width of the steep edge of the face.
    float crown;        // Width of its gentle rounding.
    float relief;       // Depth of the joints.
    float fleck;        // Brightness of the mineral flecks.
    vec3 mortar;
    float roughness;
};

// Large squared blocks with sharp chamfers. They fit the length of the frame.
Masonry graniteBlocks() {
    Masonry kind;
    kind.squared = true;
    kind.albedo = graniteAlbedo;
    kind.courseHeight = 0.52;
    kind.waviness = vec3(0.013, 0.013, 0.017);
    kind.cornerRadius = 0.045;
    kind.chamfer = 0.037;
    kind.crown = 0.10;
    kind.relief = 0.035;
    kind.fleck = 0.050;
    kind.mortar = vec3(0.029, 0.039, 0.053);
    kind.roughness = 0.61;
    return kind;
}

// Warm rounded stones.
Masonry fieldstones() {
    Masonry kind;
    kind.squared = false;
    kind.albedo = fieldstoneAlbedo;
    kind.courseHeight = 0.39;
    kind.waviness = vec3(0.046, 0.046, 0.068);
    kind.cornerRadius = 0.085;
    kind.chamfer = 0.073;
    kind.crown = 0.16;
    kind.relief = 0.070;
    kind.fleck = 0.038;
    kind.mortar = vec3(0.075, 0.057, 0.045);
    kind.roughness = 0.78;
    return kind;
}

// Fit a whole number of pitches to each half-run. Stagger alternate courses
// without putting a joint through the inside of the rounded corner.
vec4 graniteSection(vec2 p, float row) {
    vec2 halfSpan = 0.5 * scene.boardSize + scene.frameHalfWidth;
    vec2 pitch = halfSpan / max(round(halfSpan / 1.24), vec2(1.0));
    vec2 grid = p / pitch + vec2(0.2, -0.2) * (2.0 * mod(row, 2.0) - 1.0);
    vec2 delta = fract(grid + 0.5) - 0.5;
    vec2 distanceToFace = (0.5 - abs(delta)) * pitch;
    vec2 axis = distanceToFace.x < distanceToFace.y ? vec2(1, 0) : vec2(0, 1);
    float tint = fract(dot(floor(grid + 0.5), vec2(0.38197, 0.72361)) + row * 0.571);
    return vec4(min(distanceToFace.x, distanceToFace.y), -axis * sign(delta), tint);
}

vec4 fieldstoneSection(vec2 p, float row, float lod) {
    const float width = 0.60;
    vec2 uv = p / (8.0 * width) + row * vec2(0.375, 0.618);
    vec4 cell = textureLod(garden, vec3(uv, fieldstoneLayer), lod);
    return vec4(cell.r * width, (cell.gb * 255.0 - 128.0) / 127.0, cell.a);
}

Stone stoneAt(vec3 p, Masonry kind, vec3 irregularity, float lod) {
    float height = kind.courseHeight;
    // Keep the last bed joint below the shoulder so the cap belongs to the top course.
    p += irregularity * kind.waviness;
    float grid = (p.z - scene.wallHeight) / height + 0.68;
    float row = floor(grid);
    vec4 side = kind.squared ? graniteSection(p.xy, row) : fieldstoneSection(p.xy, row, lod);
    float dz = fract(grid) - 0.5;
    vec2 d = vec2(side.x, height * (0.5 - abs(dz)));
    float radius = kind.cornerRadius;
    vec2 corner = max(radius - d, vec2(0));
    float arc = length(corner);
    float edge = arc > 0.0 ? radius - arc : min(d.x, d.y);
    vec3 inward = vec3(side.yz * corner.x, -sign(dz) * corner.y) / max(arc, 0.0001);
    if (arc == 0.0)
        inward = d.x < d.y ? vec3(side.yz, 0.0) : vec3(0.0, 0.0, -sign(dz));
    return Stone(edge, inward, side.w);
}

// The relief is carved inward from the mesh surface, with a broad curvature
// across fieldstone faces and sharper chamfers on the squared granite blocks.
float stoneFace(float edge, Masonry kind) {
    return 0.72 * smoothstep(0.003, kind.chamfer, edge) +
           0.28 * smoothstep(0.012, kind.crown, edge);
}

float profileSlope(float edge, float a, float b) {
    float t = clamp((edge - a) / (b - a), 0.0, 1.0);
    return 6.0 * t * (1.0 - t) / (b - a);
}

float faceSlope(float edge, Masonry kind) {
    return 0.72 * profileSlope(edge, 0.003, kind.chamfer) +
           0.28 * profileSlope(edge, 0.012, kind.crown);
}

// Trace from the highest plane of the stone to the first relief intersection.
// Fade the offset at the silhouette and at subpixel distances. Interpolate the
// final interval so a moving camera does not show successive depth layers.
Stone reliefIntersection(inout vec3 p, vec3 ray, Masonry kind, vec3 warp, float lod) {
    Stone block = stoneAt(p, kind, warp, lod);
    float previous = 1.0 - stoneFace(block.edge, kind);
    if (previous <= 0.0 || dot(ray, ray) < 1e-8) return block;
    const int steps = 16;
    for (int i = 1; i <= steps; ++i) {
        float t = float(i) / float(steps);
        block = stoneAt(p + t * ray, kind, warp, lod);
        float gap = 1.0 - stoneFace(block.edge, kind) - t;
        if (gap <= 0.0) {
            float hit = t + gap / (float(steps) * max(previous - gap, 1e-6));
            p += hit * ray;
            return stoneAt(p, kind, warp, lod);
        }
        previous = gap;
    }
    p += ray;
    return block;
}

// Follow the light back up from the intersection. A higher adjacent stone
// attenuates direct light until the ray clears its rounded shoulder.
float reliefLight(vec3 p, vec3 n, vec3 light, float face, float depth,
                  Masonry kind, vec3 warp, float lod) {
    float cosine = dot(light, n);
    if (face >= 0.99 || cosine <= 0.0 || depth <= 0.0) return 1.0;
    float remaining = 1.0 - face;
    vec3 ray = (light - n * cosine) * (depth * remaining / max(cosine, 0.28));
    float blocked = 0.0;
    const int steps = 6;
    for (int i = 1; i < steps; ++i) {
        float t = float(i) / float(steps);
        float surface = stoneFace(stoneAt(p + t * ray, kind, warp, lod).edge, kind);
        float height = face + remaining * t;
        blocked = max(blocked, smoothstep(0.025, 0.15, surface - height));
    }
    return 1.0 - 0.80 * blocked * smoothstep(0.0, 0.18, cosine);
}

void masonry(int finish, vec3 p, vec3 n, vec3 view, vec3 light, float footprint, inout float coating,
             out vec3 color, inout vec3 normal, out float roughness, out vec2 shading) {
    Masonry kind = fieldstones();
    if (finish == solidGranite) kind = graniteBlocks();
    // Sample the rock at two nonparallel slants. This keeps mineral flecks
    // continuous around a bend without stretching them up a vertical face.
    float lod = log2(max(footprint * float(textureSize(garden, 0).x) / 4.8, 0.001));
    vec2 uv = p.xy + vec2(0.73, -1.13) * p.z;
    vec4 rock = textureLod(garden, vec3(uv / 3.1, stoneGrainLayer), lod + 0.63) - 0.5;
    vec4 mineral = textureLod(garden, vec3((p.yz + vec2(0.61, 0.87) * p.x) / 2.1, stoneGrainLayer), lod + 1.2) - 0.5;
    vec3 warp = vec3(rock.g, mineral.g, rock.r + 0.55 * mineral.r + 0.22 * rock.g);
    float detail = 1.0 - smoothstep(0.035, 0.14, footprint);
    float depth = kind.relief;
    float cosine = dot(view, n);
    float amount = smoothstep(0.12, 0.52, cosine) * detail * (1.0 - coating);
    vec3 offset = (n * cosine - view) * (depth * amount / max(0.38, cosine));
    vec3 hit = p;
    Stone block = reliefIntersection(hit, offset, kind, warp, lod);
    float edge = block.edge;
    float aa = clamp(0.45 * footprint, 0.003, 0.035);
    float fill = smoothstep(0.010 - aa, 0.016 + aa, edge);
    float face = stoneFace(edge, kind);
    float flecks = smoothstep(0.16, 0.30, rock.a + mineral.b * 0.38);
    float grain = dot(rock.rgb, vec3(0.25, 0.15, 0.22)) + 0.18 * mineral.g;
    vec3 base = kind.albedo;
    vec3 pigment = base * (1.0 + grain + (block.tint - 0.5) * vec3(0.48, 0.58, 0.70));
    pigment += kind.fleck * flecks;
    color = mix(kind.mortar * (1.0 + grain), pigment * (0.68 + 0.32 * face), fill);
    if (coating > 0.0) {
        // Soil reaches higher in recessed joints. Both ends of the fillet
        // still match the adjoining surfaces exactly.
        float seam = 1.0 - face;
        float deposit = 0.72 * seam + 1.2 * rock.r + 0.55 * mineral.g;
        coating += clamp(deposit, -1.0, 1.0) * coating * (1.0 - coating);
        float moss = seam * smoothstep(0.12, 0.31, mineral.r + rock.g * 0.54);
        color = mix(color, vec3(0.093, 0.155, 0.039) * (1.0 + rock.b), moss * smoothstep(0.0, 0.32, coating));
    }
    // Fade unresolved joints towards the average course colour. At a grazing
    // angle several rows can land in a pixel even at a close zoom.
    color = mix(0.81 * base, color, detail);
    vec3 chip = vec3(rock.b, mineral.b, mineral.a);
    vec3 slope = block.inward * (depth * faceSlope(edge, kind)) + chip * 0.23;
    slope -= n * dot(n, slope);
    normal = normalize(normal - mat3(draw.model) * slope * detail);
    roughness = mix(0.94, kind.roughness, mix(0.81, fill, detail)) - 0.10 * flecks;
    // The recessed mortar receives less ambient light than the exposed face.
    float exposed = detail * (1.0 - coating);
    shading.x = 1.0 - 0.44 * (1.0 - face) * exposed;
    shading.y = mix(1.0, reliefLight(hit, n, light, face, depth * exposed, kind, warp, lod), exposed);
}

// A single stone of the same rock as the slab of an altar, see altarStone().
void dressedStone(vec3 p, vec3 n, float footprint, inout vec3 color, inout vec3 normal, inout float roughness) {
    const float tile = 1.0; // In metres, as on an altar.
    // The slant keeps the grain from stretching down an upright face.
    vec2 uv = (p.xy + vec2(0.73, -1.13) * p.z) / tile;
    float lod = log2(max(footprint * float(textureSize(garden, 0).x) / tile, 0.001));
    vec4 rock = textureLod(garden, vec3(uv, stoneGrainLayer), lod) - 0.5;
    color = color * (1.0 + dot(rock.rgb, vec3(0.38, 0.25, 0.33))) + 0.034 * smoothstep(0.15, 0.32, rock.a);
    vec3 slope = 0.19 * vec3(rock.b, rock.a, rock.g);
    slope -= n * dot(n, slope);
    normal = normalize(normal - mat3(draw.model) * slope);
    roughness = 0.73;
}

#endif
