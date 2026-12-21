#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"
#include "color_space.glsl"

layout(location = 0) in vec3 localPosition;
layout(location = 1) in vec3 localDirection;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in float vertexOpacity;
layout(location = 5) in vec2 materialPoint;
layout(location = 0) out vec4 pixel;

layout(set = 0, binding = 3) uniform sampler2D sightMask;
layout(set = 0, binding = 4) uniform sampler2D skyAtlas;
#include "optical_material.glsl"
#include "diffuse_source.glsl"

// The CPU bakes this field once per layout. BoardMesh::materialAt samples the same
// 32x32 signed lattice, using the same coordinates, bilinear interpolation and zero contour.
layout(std430, set = 0, binding = 2) readonly buffer FloorPattern {
    float samples[1024];
    vec4 gardenTransform;
    ivec4 gardenBounds;
    vec4 groups[];
} pattern;

float node(ivec2 p) {
    return pattern.samples[p.y * 32 + p.x];
}

float roughField(vec2 p) {
    vec2 grid = clamp(p / scene.boardSize.xy + 0.5, 0.0, 1.0) * 31.0;
    ivec2 cell = min(ivec2(grid), ivec2(30));
    vec2 f = grid - vec2(cell);
    return mix(mix(node(cell), node(cell + ivec2(1, 0)), f.x),
               mix(node(cell + ivec2(0, 1)), node(cell + ivec2(1)), f.x), f.y);
}

// Estimate the fraction of a step to the nearest zero crossing on either axis.
// Only an opposite sign within the planting margin can start a blend. This also
// handles a flat patch close to zero without spreading gravel over the lawn.
float gravelEdge(vec2 p) {
    float v = roughField(p);
    vec2 stepX = vec2(scene.floorFinish.w, 0.0);
    vec4 nearby = vec4(roughField(p + stepX), roughField(p - stepX),
                       roughField(p + stepX.yx), roughField(p - stepX.yx));
    vec4 across = -sign(v) * nearby;
    float farSide = max(max(across.x, across.y), max(across.z, across.w));
    return farSide > 0.0 ? v / (abs(v) + farSide) : sign(v);
}

#include "football.glsl"
#include "garden.glsl"
#include "masonry.glsl"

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

float lightVisibility(vec3 receiver, vec3 normal) {
    vec3 origin = receiver + normal * (0.32 * scene.shadow.x);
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

vec3 fieldPaint(vec3 base, vec2 point, vec2 dx, vec2 dy, out vec3 emission) {
    emission = vec3(0.0);
    for (int i = 0; i < scene.markers.length(); ++i) {
        vec4 marker = scene.markers[i];
        if (marker.z <= 0.0) continue;
        vec2 p = (point - marker.xy) / marker.z;
        float r = length(p);
        if (r > 1.85) continue;
        // Project the material gradients onto the radius. The center has no ring edge.
        vec2 radial = p / max(r, 1e-6);
        float aa = clamp((abs(dot(radial, dx)) + abs(dot(radial, dy))) / marker.z, 0.003, 0.08);

        bool start = i == 0, goal = i == 1, checkpoint = i >= 2;
        vec3 tint = scene.markerPaint[i].rgb;
        float highlighted = checkpoint ? step(1.0, marker.w) : scene.markerPaint[i].w;
        float outline = ringCoverage(r, checkpoint ? scene.checkpointRadiusFactor : 0.96, 0.030, aa);
        float paint = max((1.0 - smoothstep(0.0, 1.0, r)) * 0.12, outline * mix(0.55, 0.86, highlighted));
        if (start && highlighted > 0.0) paint = max(paint, 0.72 * ringCoverage(r, 0.76, 0.025, aa));
        if (goal) paint = max(paint, 0.65 * ringCoverage(r, 0.28, 0.025, aa));
        // A captured checkpoint shares the start's tint. Its remaining track remembers the visit.
        bool visited = checkpoint && scene.markerPaint[i].w > 0.0;
        vec3 fillTint = checkpoint ? scene.markerPaint[0].rgb : tint;
        float fill = 0.0;
        if (!start && (marker.w > 0.0 || visited)) {
            const float halfWidth = 0.055;
            // Preserve the checkpoint's outside edge when swapping the two stroke widths.
            float radius = goal ? 1.08 : 0.99 - halfWidth;
            float track = ringCoverage(r, radius, halfWidth, aa);
            float distanceToRing = abs(r - radius);
            if (distanceToRing < 3.0 * halfWidth) {
                bool lit = marker.w >= 1.0;
                if (!lit && marker.w > 0.0) {
                    float arc = fract(atan(p.x, abs(p.y) < 1e-6 ? 1e-6 : p.y) / 6.2831853);
                    lit = arc <= marker.w;
                }
                if (lit) fill = track;
                else paint = max(paint, 0.30 * track);
                // Local glow follows the lit stroke and is occluded like the floor itself.
                float halo = 1.0 - smoothstep(0.0, 3.0 * halfWidth, distanceToRing);
                vec3 light = lit ? fillTint : visited ? 0.12 * tint : vec3(0.0);
                emission += light * (0.65 * track + 0.18 * halo * halo);
            }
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
        base = mix(mix(base, tint, paint), fillTint, fill);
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
    vec3 ember = mix(vec3(0.10, 0.002, 0.001), vec3(1.0, 0.13, 0.006), heat);
    if (uv.y < 0.0) {
        float d = abs(uv.x);
        float core = 1.0 - smoothstep(0.08, 0.16 + aa, d);
        float halo = exp2(-4.0 * d) * (1.0 - smoothstep(0.65, 1.0, d));
        return vec4(ember * core + vec3(0.20, 0.006, 0.002) * halo * halo * (0.12 + 0.88 * heat)
                    + vec3(0.45, 0.16, 0.017) * halo * flash, 1.0);
    }
    float height = mix(0.40, 1.0, heat);
    float fade = 1.0 - smoothstep(0.0, height, uv.y);
    float opacity = fade * fade * (0.14 + 0.66 * heat + 0.22 * flash);
    return vec4(ember + vec3(0.2, 0.12, 0.03) * flash, opacity * opacity);
}

#include "night_sky.glsl"

// Every surface in the same board-space column shares one fog transition.
vec2 sightAt(vec2 p) {
    vec2 field = textureLod(sightMask, p * scene.sight.xy + 0.5, 0.0).rg;
    float direct = 1.0 - smoothstep(scene.sight.z, scene.sight.w, field.r * scene.sight.w);
    // FogClock advances by 32 UNORM steps per half-life. 255 means unexplored or expired.
    float memory = field.g < 1.0 ? exp2(-field.g * (255.0 / 32.0)) : 0.0;
    // Only the part no longer in sight contributes to the dim, cool silhouette.
    return vec2(direct, 0.23 * max(memory - direct, 0.0));
}

// The additive pass uses the same weights without adding the sky a second time.
vec3 seenColor(vec3 color, vec2 sight) {
    float grey = dot(color, vec3(0.21, 0.72, 0.07));
    vec3 faded = mix(color, grey * vec3(0.76, 0.87, 1.0), 0.68);
    return color * sight.x + faded * sight.y;
}

// Apply the same priorities as BoardMesh::materialAt. Only a grass/gravel
// boundary is soft. The cup and non-floor overrides retain their own finish.
SurfacePaint surfacePaint(vec2 point, float chart, vec3 color, bool floorBase,
                          inout float coating, mat2 grad, bool detail, out bool chartOverride) {
    // Check overrides in the surface's own chart before carrying the garden
    // over a shaft lip or up the bank at the foot of a wall.
    float finish = 0.0;
    chartOverride = false;
    if (chart != 0.0) {
        for (int i = scene.materialRegions.length() - 1; i >= 0; --i) {
            vec4 region = scene.materialRegions[i];
            if (region.w != chart || region.z <= 0.0 || distance(point, region.xy) > region.z) continue;
            vec4 paint = scene.regionAppearance[i];
            chartOverride = true;
            coating = 0.0;
            floorBase = false;
            finish = paint.w;
            color = paint.rgb;
            break;
        }
        if (!floorBase && finish == 0.0) return SurfacePaint(color, vec2(0), 0.65, 0.0, 0.0);
    }
    if (!floorBase)
        return gardenPaint(point, finish == 2.0 ? 1.0 : -1.0, finish == 3.0, grad, detail,
                           finish == 2.0, vec2(0));

    // Blend soil at the fragment. Choose each whole stone at its fixed centre.
    if (chart != 0.0) point = localPosition.xy;
    float edge = -1.0;
    bool keepStone = false;
    vec2 center = point, soilSlope = vec2(0);
    if (detail) center = stoneCenter(point, soilSlope);
    finish = distance(point, scene.markers[1].xy) < scene.cup.x ? 3.0 : 1.0;
    if (finish == 1.0 && scene.floorFinish.z > 0.5) {
        edge = gravelEdge(point);
        keepStone = detail && roughField(center) > 0.0;
    }
    for (int i = 0; i < scene.materialRegions.length(); ++i) {
        vec4 region = scene.materialRegions[i];
        if (region.w != 0.0 || region.z <= 0.0) continue;
        vec4 paint = scene.regionAppearance[i];
        if (finish == 1.0 && (paint.w == 1.0 || paint.w == 2.0)) {
            // Union a gravel disk or subtract a smooth disk. Last override wins.
            float d = (region.z - distance(point, region.xy)) / scene.floorFinish.w;
            edge = paint.w == 2.0 ? max(edge, d) : min(edge, -d);
            edge = clamp(edge, -1.0, 1.0);
            if (detail && distance(center, region.xy) <= region.z) keepStone = paint.w == 2.0;
        } else if (distance(point, region.xy) <= region.z) {
            color = paint.rgb;
            finish = paint.w == 2.0 ? 1.0 : paint.w;
            edge = paint.w == 2.0 ? 1.0 : -1.0;
            keepStone = paint.w == 2.0;
        }
    }
    if (finish == 0.0) return SurfacePaint(color, vec2(0), 0.65, 0.0, 0.0);
    if (detail && keepStone) {
        // The blurred footprint includes curved ends and the frame. A centre in
        // the wall's margin leaves bare soil across the whole pebble and its shadow.
        keepStone = textureLod(contactMap, boardUV(center), 0.0).r < 0.16;
    }
    return gardenPaint(point, edge, finish == 3.0, grad, detail, keepStone, soilSlope);
}

vec3 reliefColor(vec3 color, float z) {
    float elevation = clamp(z / scene.boardSize.z, -1.0, 1.0);
    return color * (vec3(1.0) + vec3(0.17, 0.115, 0.052) * elevation);
}

#include "indirect_light.glsl"
#include "lava_light.glsl"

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
            pixel.rgb = seenColor(compressHighlight(pixel.rgb), sight);
            return;
        }
    }
    // Only draw-wide branches may precede screen derivatives. Fog can split a fragment quad.
    vec2 dx = dFdx(materialPoint), dy = dFdy(materialPoint);
    mat2 groundGrad = mat2(dFdx(localPosition.xy), dFdy(localPosition.xy));
    float footprint = max(length(dFdx(localPosition)), length(dFdy(localPosition)));
    float cracks = 0.0;
    if (shaft)
        cracks = fissure((localPosition.xy + localPosition.z * vec2(0.38, 0.27)) * 3.0);
    // Keep depth even in the dark so a light column cannot shine through a wall.
    if (sight.x + sight.y <= 0.0) {
        pixel = vec4(nightSky(), 0.0);
        return;
    }
    // The rounded lip starts tangent to the floor. Carry the same garden coordinates and
    // finish over its shoulder, then expose rock as the local normal turns into the shaft.
    float coating = shaft ? smoothstep(0.04, 0.82, normalize(localDirection).z)
                          : wall ? smoothstep(0.0, 0.75, vertexOpacity) : 0.0;
    vec3 color = mode == 2.0 ? football(normalize(localDirection)) : draw.color.rgb;
    if (mode > 0.5) {
        bool ball = mode == 2.0;
        vec3 smoothNormal = normalize(worldNormal);
        vec3 normal = smoothNormal;
        vec3 light = normalize(scene.lightDirection.xyz);
        vec3 eye = normalize(scene.eye.xyz - worldPosition);
        GardenLight plants = GardenLight(vec2(1.0), 0.0);
        vec3 receiver = worldPosition;
        vec3 fillNormal = smoothNormal;
        float roughness = ball ? scene.ballFinish.x : shaft ? 0.88 : 0.65;
        float lawn = 0.0;
        vec3 markerEmission = vec3(0.0);
        vec2 wallShading = vec2(1.0);
        bool chartOverride = false;
        if (mode == 1.0 || mode == 3.0) {
            // The gradients were taken before any fragment could exit in the fog.
            bool floorBase = mode == 3.0 || coating > 0.0;
            SurfacePaint paint = surfacePaint(materialPoint, draw.options.y, color, floorBase,
                                              coating, floorBase ? groundGrad : mat2(dx, dy), true, chartOverride);
            if (wall && coating > 0.0) bankPaint(paint, footprint);
            color = paint.color;
            lawn = paint.lawn;
            bool coated = shaft || (wall && coating > 0.0);
            roughness = shaft ? mix(roughness, paint.roughness, coating) : paint.roughness;
            vec2 slope = paint.slope;
            vec3 perturbation = vec3(slope, 0);
            if (!coated && (draw.options.y == 1.0 || draw.options.y == 2.0)) perturbation = vec3(0, slope);
            if (!coated && (draw.options.y == 3.0 || draw.options.y == 4.0)) perturbation = vec3(slope.x, 0, slope.y);
            normal = normalize(normal - mat3(draw.model) * perturbation * (shaft ? coating : 1.0));
        }
        if ((mode == 3.0 && draw.options.y == 0.0) || coating > 0.0) {
            if (lawn > 0.0) {
                vec3 press = grassPressure(localPosition.xy);
                float pressure = press.z * lawn;
                float lift = (shaft || wall ? coating : 1.0) * (1.0 - 0.90 * pressure);
                // Tips splay away from the track. Roots, stone boundaries and marker UVs stay fixed.
                vec2 tips = localPosition.xy - press.xy * (0.12 * scene.boardSize.z * pressure);
                normal = normalize(mix(normal, smoothNormal, 0.80 * pressure));
                roughness = mix(roughness, 0.38, pressure);
                mat3 toBoard = mat3(scene.worldToBoard);
                vec3 viewStep = gardenRay(eye, smoothNormal);
                vec2 viewRay = (toBoard * viewStep).xy;
                vec2 sunRay = (toBoard * gardenRay(light, smoothNormal)).xy;
                bladeTips(color, normal, plants, tips, groundGrad, viewRay, sunRay, lift, lawn);
                color *= 1.0 - vec3(0.34, 0.29, 0.15) * pressure;
                if (!wall)
                    plantGroups(color, normal, plants, tips, groundGrad, smoothNormal, viewRay, sunRay, lift);
                // Read the wall and ball shadows at the same height as the visible plant.
                receiver += plants.height * viewStep;
            }
            fillNormal = normal;
            color = reliefColor(color, localPosition.z);
            if (shaft) color = mix(draw.color.rgb, color, coating);
            else if (!wall) color = fieldPaint(color, materialPoint, dx, dy, markerEmission);
        }
        if (wall && !chartOverride && coating < 1.0) {
            vec3 rockColor, rockNormal = smoothNormal;
            float rockRoughness;
            mat3 toBoard = mat3(scene.worldToBoard);
            masonry(localPosition, normalize(localDirection), toBoard * eye, toBoard * light,
                    footprint, coating, rockColor, rockNormal, rockRoughness, wallShading);
            color = mix(rockColor, color, coating);
            roughness = mix(rockRoughness, roughness, coating);
            normal = normalize(mix(rockNormal, normal, coating));
            fillNormal = normal;
        }
        OpticalMaterial material = OpticalMaterial(color, roughness, ball ? scene.ballFinish.y : 0.0, markerEmission);
        if (shaft || lava) {
            float heat = lavaHeat(localPosition.xy);
            float flash = impactGlow(localPosition.xy);
            if (lava) {
                material.baseColor = vec3(0.0);
                material.emission = vec3(.006, .0013, .0017) + vec3(.003, .0005, .0002) * heat
                                  + vec3(.92, .035, .003) * flash + vec3(.10, .13, .01) * flash * flash;
            } else {
                float depth = localPosition.z - scene.boardSize.w;
                // Only the fissures themselves glow. The rock receives light from the visible disk.
                float vein = cracks * (1.0 - coating) * (1.0 - smoothstep(0.0, veinHeight(flash), depth));
                material.emission = vein * veinRadiance(heat, flash);
            }
        }
        // Lava is self-luminous. The contact map only attenuates ambient light.
        if (lava) color = material.emission;
        else {
            float visible = dot(smoothNormal, light) > 0.0 ? lightVisibility(receiver, smoothNormal) : 0.0;
            vec3 n = ball ? normalize(localPosition - scene.ball.xyz) : normalize(localDirection);
            IndirectLight indirect = reflectedLight(localPosition, n, ball, wall);
            if (shaft)
                indirect.occlusion = combineOcclusion(indirect.occlusion, shaftOcclusion(localPosition) * (1.0 - coating));
            indirect.occlusion = combineOcclusion(indirect.occlusion, 1.0 - plants.transmission.y);
            indirect.occlusion = combineOcclusion(indirect.occlusion, 1.0 - wallShading.x);
            float direct = visible * plants.transmission.x * wallShading.y;
            color = shade(material, fillNormal, normal, light, eye, direct, indirect);
            mat3 toBoard = mat3(scene.worldToBoard);
            color += lavaLight(localPosition, n, toBoard * normal, toBoard * eye, material, ball);
        }
    }
    if (mode > 0.5)
        color = compressHighlight(color);
    if (sight.x < 1.0)
        color = seenColor(color, sight) + nightSky() * (1.0 - sight.x - sight.y);
    // All opaque surfaces, including the ball, expose direct visibility to the
    // refraction pass. Beacons retain their opacity for blending.
    pixel = vec4(color, mode == 0.0 ? draw.color.a * vertexOpacity : sight.x);
}
