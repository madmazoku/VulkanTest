#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec3 localPosition;
layout(location = 1) in vec3 localDirection;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in float vertexOpacity;
layout(location = 5) in vec2 materialPoint;
layout(location = 0) out vec4 pixel;

layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 lightDirection; // World-space direction towards the light.
    vec4 eye;
    vec4 boardSize; // Board extent XY, standard ball radius, lava elevation.
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, reserved.
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint, w selects plain (0), smooth (1) or rough (2) checkerboard.
    vec4 markers[4];
    vec4 markerPaint[4]; // Tint RGB and highlight.
    vec4 cup; // Material radius and rolling resistance.
    vec4 lava;
    vec4 skyOffset; // Displacement XY, framebuffer size ZW.
    vec4 skyMotion; // Galaxy spin XY, cloud drift, meteor intensity.
    vec4 meteor; // Head XY, unit travel direction ZW.
    vec4 sight; // Inverse XY extent, wall half-width, distance limit.
    vec4 shadow; // World units per texel, receiver slope scale, linear filtering, reserved.
    vec3 roomUp;
    float skyBrightness;
    vec4 ball; // Board-space center and radius.
    vec4 contact; // Inverse map span, wall height, reserved.
    mat4 worldToBoard;
} scene;
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = 3) uniform sampler2D sightMask;
layout(set = 0, binding = 4) uniform sampler2D skyAtlas;
layout(set = 0, binding = 5) uniform sampler2D contactMap;

// The CPU bakes this field once per layout. BoardMesh::materialAt samples the same
// 32x32 signed lattice, using the same coordinates, bilinear interpolation and zero contour.
layout(std140, set = 0, binding = 2) uniform FloorPattern {
    vec4 packedSamples[256];
} pattern;

float node(ivec2 p) {
    int i = p.y * 32 + p.x;
    return pattern.packedSamples[i / 4][i % 4];
}

bool roughAt(vec2 p) {
    vec2 grid = clamp(p / scene.boardSize.xy + 0.5, 0.0, 1.0) * 31.0;
    ivec2 cell = min(ivec2(grid), ivec2(30));
    vec2 f = grid - vec2(cell);
    return mix(mix(node(cell), node(cell + ivec2(1, 0)), f.x),
               mix(node(cell + ivec2(0, 1)), node(cell + ivec2(1)), f.x), f.y) > 0.0;
}

// Analytic gradient of a stationary, smoothly interpolated grain height field.
float grainHeight(ivec2 p) {
    uvec2 v = uvec2(p);
    uint h = v.x * 1597334677u ^ v.y * 3812015801u;
    h = (h ^ (h >> 16)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    h ^= h >> 16;
    return float(h >> 8) / 16777216.0;
}

vec2 grainSlope(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    vec2 t = f * f * (3.0 - 2.0 * f);
    float a = grainHeight(cell), b = grainHeight(cell + ivec2(1, 0));
    float c = grainHeight(cell + ivec2(0, 1)), d = grainHeight(cell + ivec2(1));
    return 6.0 * f * (1.0 - f) * vec2(mix(b-a, d-c, t.y), mix(c-a, d-b, t.x));
}

// options.x: 0 beacon, 1 lit surface, 2 football, 3 checkerboard, 4 additive lava light.
layout(push_constant) uniform Draw {
    mat4 model;
    vec4 color;
    vec4 options;
} draw;

// Each vertex of an icosahedron points at the center of a football pentagon.
const float a = 0.5257311;
const float b = 0.8506508;
const vec3 axes[12] = vec3[](
    vec3(0,a,b), vec3(0,a,-b), vec3(0,-a,b), vec3(0,-a,-b),
    vec3(a,b,0), vec3(a,-b,0), vec3(-a,b,0), vec3(-a,-b,0),
    vec3(b,0,a), vec3(b,0,-a), vec3(-b,0,a), vec3(-b,0,-a)
);

vec3 football(vec3 direction) {
    int panel = 0;
    float facing = -1.0;
    for (int i = 0; i < 12; ++i) {
        float candidate = dot(axes[i], direction);
        if (candidate > facing) {
            panel = i;
            facing = candidate;
        }
    }
    vec3 center = axes[panel];
    float edge = -1.0;
    for (int i = 0; i < 12; ++i) {
        const float neighbor = 0.4472136;
        if (abs(dot(axes[i], center) - neighbor) < 0.01) {
            vec3 tangent = (axes[i] - neighbor * center) / 0.8944272;
            edge = max(edge, dot(direction, tangent));
        }
    }
    float boundary = edge - 0.246 * facing;
    float outline = 1.0 - smoothstep(-0.007, 0.007, boundary);
    vec3 dark = panel == 0 ? vec3(0.05, 0.58, 0.72) : vec3(0.055, 0.08, 0.115);
    return mix(vec3(0.98, 0.96, 0.89), dark, outline);
}

vec3 checkerboard() {
    vec2 cells = max(vec2(1.0), round(scene.boardSize.xy));
    vec2 coordinates = (materialPoint / scene.boardSize.xy + 0.5) * cells;
    if (draw.options.y >= 1.0 && draw.options.y <= 4.0) {
        float span = draw.options.y <= 2.0 ? scene.boardSize.y : scene.boardSize.x;
        coordinates = vec2((materialPoint.x / span + 0.5) * max(1.0, round(span)), materialPoint.y);
    }
    vec2 cell = floor(coordinates);
    bool odd = mod(cell.x + cell.y, 2.0) > 0.5;
    return odd ? vec3(0.29, 0.48, 0.43) : vec3(0.39, 0.58, 0.51);
}

// A shifted 1:3:4:3:1 kernel spans six texel centers. Combine each pair in one linear lookup.
void shadowKernel(float phase, out vec3 offsets, out vec3 weights) {
    if (scene.shadow.z > 0.5) {
        vec3 pairs = vec3(4.0 - 3.0 * phase, 7.0, 1.0 + 3.0 * phase);
        offsets = vec3(-2.0, 0.0, 2.0) + vec3(3.0 - 2.0 * phase, 3.0 + phase, phase) / pairs - phase;
        weights = pairs / 12.0;
    } else {
        // Nearest-only depth samplers need continuous weights at the three nearest centers.
        float center = floor(phase + 0.5);
        float f = phase - center;
        offsets = vec3(-1.0, 0.0, 1.0) - f;
        weights = vec3(0.5 * (0.5 - f) * (0.5 - f), 0.75 - f * f, 0.5 * (0.5 + f) * (0.5 + f));
    }
}

float lightVisibility(vec3 normal) {
    vec3 origin = worldPosition + normal * (0.32 * scene.shadow.x);
    vec3 projected = (scene.lightViewProjection * vec4(origin, 1.0)).xyz;
    vec2 uv = projected.xy * 0.5 + 0.5;
    vec2 size = vec2(textureSize(shadowMap, 0));
    vec2 phase = fract(uv * size - 0.5);
    vec3 ox, oy, wx, wy;
    shadowKernel(phase.x, ox, wx);
    shadowKernel(phase.y, oy, wy);

    // Each lookup needs the depth of the receiving plane at its own offset.
    // Reusing the center depth makes an inclined floor shadow itself in diagonal bands.
    float facing = max(dot(normal, scene.lightDirection.xyz), 0.1);
    vec2 slope = (mat3(scene.lightViewProjection) * normal).xy * (scene.shadow.y / facing);
    float visible = 0.0;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) {
            vec2 offset = vec2(ox[x], oy[y]);
            float depth = projected.z + dot(offset, slope);
            visible += wx[x] * wy[y] * textureLod(shadowMap, vec3(uv + offset / size, depth), 0.0);
        }
    return visible;
}

// Fine fissures in the vertical shaft wall.
float fissure(vec2 p) {
    vec2 cell = floor(p), f = fract(p);
    float nearest = 8.0, second = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(x, y), id = cell + offset;
            vec2 jitter = fract(sin(vec2(dot(id, vec2(127.1, 311.7)), dot(id, vec2(269.5, 183.3)))) * 43758.5);
            vec2 delta = offset + 0.22 + 0.56 * jitter - f;
            float d = dot(delta, delta);
            second = min(second, max(nearest, d));
            nearest = min(nearest, d);
        }
    }
    float gap = second - nearest;
    return 1.0 - smoothstep(0.025, 0.045 + clamp(fwidth(gap), 0.015, 0.09), gap);
}

float ringCoverage(float r, float center, float width, float aa) {
    return 1.0 - smoothstep(width, width + aa, abs(r - center));
}

vec3 fieldPaint(vec3 base, vec2 dx, vec2 dy) {
    for (int i = 0; i < scene.markers.length(); ++i) {
        vec4 marker = scene.markers[i];
        if (marker.z <= 0.0) continue;
        vec2 p = (materialPoint - marker.xy) / marker.z;
        float r = length(p);
        if (r > 1.85) continue;
        // Project the material gradients onto the radius. The center has no ring edge.
        vec2 radial = p / max(r, 1e-6);
        float aa = clamp((abs(dot(radial, dx)) + abs(dot(radial, dy))) / marker.z, 0.003, 0.08);

        bool start = i == 0, goal = i == 1;
        vec3 tint = scene.markerPaint[i].rgb;
        float highlighted = scene.markerPaint[i].w;
        float paint = max((1.0 - smoothstep(0.0, 1.0, r)) * 0.12,
                          ringCoverage(r, 0.96, 0.030, aa) * mix(0.55, 0.86, highlighted));
        if (start && highlighted > 0.0) paint = max(paint, 0.72 * ringCoverage(r, 0.76, 0.025, aa));
        if (goal) paint = max(paint, 0.65 * ringCoverage(r, 0.28, 0.025, aa));
        if (!start && marker.w > 0.0) {
            float arc = fract(atan(p.x, abs(p.y) < 1e-6 ? 1e-6 : p.y) / 6.2831853);
            float track = ringCoverage(r, goal ? 1.08 : 0.79, 0.055, aa);
            paint = max(paint, track * (arc <= marker.w ? 1.0 : 0.30));
        }

        // Fold all four cardinal arrows onto one axis, then add the appropriate heads.
        vec2 q = abs(p);
        float x = max(q.x, q.y), y = min(q.x, q.y);
        float arrow = max(max(1.14 - x, x - 1.67), y - 0.058);
        float headLength = start || goal ? 0.39 : 0.24;
        float headSlope = start || goal ? 0.52 : 0.78;
        if (!goal) arrow = min(arrow, max(max(1.81 - headLength - x, x - 1.81), y - (1.81 - x) * headSlope));
        if (!start) arrow = min(arrow, max(max(1.07 - x, x - 1.07 - headLength), y - (x - 1.07) * headSlope));
        paint = max(paint, 0.84 * (1.0 - smoothstep(0.0, aa, arrow)));
        base = mix(base, tint, paint);
    }
    return base;
}

// All parts of the emission sample one travelling heat wave in board coordinates.
float lavaHeat(vec2 xy) {
    float t = scene.lava.w;
    float wave = 0.68 * sin(t * 2.35 - dot(xy, vec2(5.2, 2.6)) + 0.65 * sin(2.1 * xy.y))
               + 0.32 * sin(t * 1.63 + dot(xy, vec2(-2.7, 4.4)));
    return smoothstep(-0.68, 0.68, wave);
}

float impactGlow(vec2 xy) {
    if (scene.lava.z <= 0.0) return 0.0;
    // The falling ball hides the contact point. Start a hot front at its
    // silhouette and let it spread across the crust as the center cools.
    float remaining = scene.lava.z;
    float d = distance(xy, scene.lava.xy) / scene.boardSize.z;
    float front = 1.0 + 1.4 * (1.0 - remaining * remaining);
    float crest = exp2(-10.0 * (d - front) * (d - front));
    float pool = 1.0 - smoothstep(0.4, 2.8, d);
    return smoothstep(0.0, 0.8, remaining) * pool * (0.70 + 1.05 * crest);
}

vec4 crackLight(vec2 xy, vec2 uv, float aa) {
    float heat = lavaHeat(xy);
    float flash = impactGlow(xy);
    vec3 ember = mix(vec3(0.35, 0.025, 0.015), vec3(1.0, 0.39, 0.07), heat);
    if (uv.y < 0.0) {
        float d = abs(uv.x);
        float core = 1.0 - smoothstep(0.08, 0.16 + aa, d);
        float halo = exp2(-4.0 * d) * (1.0 - smoothstep(0.65, 1.0, d));
        return vec4(ember * core + vec3(0.48, 0.065, 0.018) * halo * (0.22 + 0.78 * heat)
                    + vec3(0.45, 0.22, 0.055) * halo * flash, 1.0);
    }
    float height = mix(0.40, 1.0, heat);
    float fade = 1.0 - smoothstep(0.0, height, uv.y);
    float opacity = fade * fade * (0.14 + 0.66 * heat + 0.22 * flash);
    return vec4(ember + vec3(0.2, 0.12, 0.03) * flash, opacity);
}

#include "night_sky.glsl"

// Every surface in the same board-space column shares one fog transition.
vec2 sightAt(vec2 p) {
    vec2 field = textureLod(sightMask, p * scene.sight.xy + 0.5, 0.0).rg;
    float direct = 1.0 - smoothstep(scene.sight.z, scene.sight.w, field.r * scene.sight.w);
    // FogClock advances by 32 UNORM steps per half-life. 255 means unexplored or expired.
    float memory = field.g < 1.0 ? exp2(-field.g * (255.0 / 32.0)) : 0.0;
    // Only the part no longer in sight contributes to the dim, cool silhouette.
    return vec2(direct, 0.52 * max(memory - direct, 0.0));
}

// The additive pass uses the same weights without adding the sky a second time.
vec3 seenColor(vec3 color, vec2 sight) {
    float grey = dot(color, vec3(0.21, 0.72, 0.07));
    vec3 faded = mix(color, grey * vec3(0.76, 0.87, 1.0), 0.68);
    return color * sight.x + faded * sight.y;
}

// Soft room fill survives direct shadows. The broad side gradient follows the
// horizontal component of the fixed light, even when the board tilts.
vec3 roomFill(vec3 normal, vec3 light) {
    float upper = 0.5 + 0.5 * dot(normal, scene.roomUp);
    vec3 hemisphere = mix(vec3(0.16, 0.15, 0.15), vec3(0.48, 0.52, 0.58), upper);
    vec3 side = light - scene.roomUp * dot(light, scene.roomUp);
    return hemisphere + 0.15 * dot(normal, side);
}

// Projected solid angle of the sphere, normalized for diffuse room light.
// The cosine approximates partial coverage when the sphere straddles the horizon.
float ballOcclusion(vec3 normal) {
    float radius = scene.ball.w;
    if (radius <= 0.0) return 0.0;
    vec3 delta = scene.ball.xyz - localPosition;
    float invD = inversesqrt(max(dot(delta, delta), radius * radius));
    float fraction = radius * invD;
    float facing = clamp(dot(normal, delta) * invD, 0.0, 1.0);
    return facing * fraction * fraction;
}

float contactOcclusion(bool ball, bool wall) {
    vec4 field = textureLod(contactMap, localPosition.xy * scene.contact.x + 0.5, 0.0);
    float coverage = field.r;
    // Only open floor contributes to the weighted elevation, including on sloping terrain.
    float floorZ = scene.contact.y * (field.g - field.b) / max(field.a, 0.01);
    float radius = ball ? scene.ball.w : scene.boardSize.z;
    float height = abs(localPosition.z - floorZ) / radius;
    float foot = 1.0 - smoothstep(0.2, 1.65, height);
    float rim = smoothstep(0.0, radius, scene.contact.y - localPosition.z);
    if (ball) {
        vec3 n = normalize(localPosition - scene.ball.xyz);
        float ground = field.a * max(-n.z, 0.0) * foot;
        return min(0.75, 0.85 * coverage * rim + 0.65 * ground);
    }
    float blocked = coverage;
    if (wall) {
        // A straight wall sees its own footprint. Above its foot keep just the extra
        // coverage in a concave corner, fading it out before the crown.
        float corner = smoothstep(0.48, 0.78, coverage);
        blocked = mix(0.35 * corner, coverage, foot) * rim;
    }
    float sphere = ballOcclusion(normalize(localDirection));
    return 1.0 - (1.0 - min(0.65, blocked)) * (1.0 - sphere);
}

void main() {
    float mode = draw.options.x;
    if (mode == 5.0) { pixel = vec4(nightSky(), 0.0); return; }
    bool shaft = draw.options.y == 5.0;
    bool lava = draw.options.y == 6.0;
    bool innerWall = draw.options.y == 7.0 || draw.options.y == 8.0;
    bool wall = (draw.options.y >= 1.0 && draw.options.y <= 4.0) || innerWall;
    vec2 sight = vec2(1.0, 0.0);
    // The ball and beacons use only ordinary depth occlusion.
    if (mode != 0.0 && mode != 2.0) {
        sight = sightAt(localPosition.xy);
        if (mode == 4.0) {
            // The fog boundary can cross a quad. Take derivatives before any fragment exits.
            float aa = clamp(fwidth(materialPoint.x), 0.02, 0.5);
            if (sight.x + sight.y <= 0.0) {
                pixel = vec4(0.0);
                return;
            }
            pixel = crackLight(localPosition.xy, materialPoint, aa);
            pixel.rgb = seenColor(pixel.rgb, sight);
            return;
        }
    }
    // Only draw-wide branches may precede screen derivatives. Fog can split a fragment quad.
    vec2 dx = dFdx(materialPoint), dy = dFdy(materialPoint);
    float cracks = 0.0;
    if (shaft)
        cracks = fissure((localPosition.xy + localPosition.z * vec2(0.38, 0.27)) * 3.0);
    // Keep depth even in the dark so a light column cannot shine through a wall.
    if (sight.x + sight.y <= 0.0) {
        pixel = vec4(nightSky(), 0.0);
        return;
    }
    // The rounded lip starts tangent to the floor. Carry the same checker coordinates and
    // finish over its shoulder, then expose rock as the local normal turns into the shaft.
    float coating = shaft ? smoothstep(0.04, 0.82, normalize(localDirection).z) : 0.0;
    vec3 color = mode > 2.5 || coating > 0.0 ? checkerboard()
               : mode > 1.5 ? football(normalize(localDirection))
               : draw.color.rgb;
    float finish = mode > 2.5 || coating > 0.0 ? 1.0 : 0.0;
    if (finish > 0.5 && scene.floorFinish.z > 0.5 && roughAt(materialPoint))
        finish = 2.0;
    if (finish > 0.5 && distance(materialPoint, scene.markers[1].xy) < scene.cup.x)
        finish = 3.0;
    // Match BoardMesh::materialAt: the last matching region takes precedence.
    for (int i = scene.materialRegions.length() - 1; i >= 0; --i) {
        vec4 region = scene.materialRegions[i];
        if (region.w == draw.options.y && region.z > 0.0 &&
            distance(materialPoint, region.xy) <= region.z) {
            vec4 appearance = scene.regionAppearance[i];
            if (shaft) coating = 0.0;
            finish = appearance.w;
            color = finish > 0.5 ? checkerboard() : appearance.rgb;
            break;
        }
    }
    if (finish > 2.5) color = mix(color, vec3(0.46, 0.34, 0.12), 0.45);
    if (mode > 0.5) {
        vec3 normal = normalize(worldNormal);
        vec3 light = normalize(scene.lightDirection.xyz);
        // Use the smooth surface for broad fill and the grain below for direct light.
        vec3 fill = roomFill(normal, light);
        float visible = dot(normal, light) > 0.0 ? lightVisibility(normal) : 0.0;
        float roughness = 0.0;
        if (finish > 0.5) {
            float resistance = finish > 2.5 ? scene.cup.y : finish > 1.5 ? scene.floorFinish.y : scene.floorFinish.x;
            roughness = smoothstep(0.0, 0.15, resistance);
            // Blend grain at two orientations to avoid embossing the sampling grid into the floor.
            const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
            vec2 footprint = abs(dx) + abs(dy);
            float pixelWidth = max(footprint.x, footprint.y);
            vec2 resolved = 1.0 - smoothstep(vec2(0.35), vec2(1.0), pixelWidth * vec2(19.0, 29.0));
            vec2 slope = roughness * (0.78 * resolved.x * grainSlope(materialPoint * 19.0)
                       + 0.44 * resolved.y * transpose(turn) * grainSlope(turn * materialPoint * 29.0));
            vec3 perturbation = vec3(slope, 0);
            if (draw.options.y == 1.0 || draw.options.y == 2.0) perturbation = vec3(0, slope);
            if (draw.options.y == 3.0 || draw.options.y == 4.0) perturbation = vec3(slope.x, 0, slope.y);
            normal = normalize(normal - mat3(draw.model) * perturbation * (shaft ? coating : 1.0));
            // Diffuse finish remains legible at overview zoom, after fine grain filters away.
            float luminance = dot(color, vec3(0.21, 0.72, 0.07));
            color = mix(color, vec3(luminance), 0.24 * roughness) * (1.0 - 0.17 * roughness);
        }
        if ((mode == 3.0 && draw.options.y == 0.0) || coating > 0.0) {
            float elevation = clamp(localPosition.z / scene.boardSize.z, -1.0, 1.0);
            color *= vec3(1.0) + vec3(0.08, 0.055, 0.025) * elevation;
            if (shaft) color = mix(draw.color.rgb, color, coating);
            else color = fieldPaint(color, dx, dy);
        }
        float facing = max(0.0, dot(normal, light));
        if (shaft) color *= mix(0.20, 1.0, smoothstep(0.25, 1.20, localPosition.z - scene.boardSize.w));
        float lit = facing * visible;
        // Remove only indirect light. Direct shadows, highlights and emissive materials
        // retain their own visibility and never receive a second darkening pass.
        float occluded = lava ? 0.0 : contactOcclusion(mode == 2.0, wall);
        color *= fill * (1.0 - occluded) + (vec3(1.0) - fill) * lit;
        if (finish > 0.5) {
            vec3 halfDirection = normalize(light + normalize(scene.eye.xyz - worldPosition));
            float gloss = pow(max(0.0, dot(normal, halfDirection)), mix(58.0, 7.0, roughness));
            color += vec3(mix(0.16, 0.035, roughness) * gloss * visible * (shaft ? coating : 1.0));
        }
        if (wall && finish < 0.5) {
            vec3 halfDirection = normalize(light + normalize(scene.eye.xyz - worldPosition));
            color += vec3(0.075 * pow(max(0.0, dot(normal, halfDirection)), 14.0) * visible);
        }
        if (shaft || lava) {
            float heat = lavaHeat(localPosition.xy);
            float flash = impactGlow(localPosition.xy);
            if (lava) {
                color = vec3(0.068, 0.017, 0.022) + vec3(0.022, 0.006, 0.002) * heat
                      + vec3(0.91, 0.18, 0.016) * flash
                      + vec3(0.10, 0.25, 0.095) * flash * flash;
            } else {
                float bounce = 1.0 - smoothstep(0.0, 0.85, localPosition.z - scene.boardSize.w);
                color += bounce * (vec3(0.17, 0.032, 0.012) + vec3(0.55, 0.10, 0.025) * cracks)
                       * (0.15 + 0.85 * heat);
                color += bounce * flash * (vec3(0.53, 0.11, 0.02) + vec3(0.55, 0.28, 0.07) * cracks);
            }
        }
        if (mode > 1.5 && mode < 2.5) {
            vec3 toEye = normalize(scene.eye.xyz - worldPosition);
            float highlight = pow(max(0.0, dot(normal, normalize(light + toEye))), 48.0);
            float rim = pow(1.0 - max(0.0, dot(normal, toEye)), 3.0);
            color += vec3(0.32 * highlight * visible) + vec3(0.07, 0.10, 0.12) * rim;
            // A warm reflection remains visible even when the ball covers most of the lava.
            color += vec3(1.0, 0.32, 0.045) * smoothstep(0.0, 0.8, scene.lava.z) * (0.12 + 0.88 * rim);
        }
    }
    if (sight.x < 1.0)
        color = seenColor(color, sight) + nightSky() * (1.0 - sight.x - sight.y);
    // All opaque surfaces, including the ball, expose direct visibility to the
    // refraction pass. Beacons retain their opacity for blending.
    pixel = vec4(color, mode == 0.0 ? draw.color.a * vertexOpacity : sight.x);
}
