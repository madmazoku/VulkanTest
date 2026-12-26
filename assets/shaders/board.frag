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
layout(location = 6) noperspective in vec2 triangleCoord;
layout(location = 0) out vec4 pixel;

layout(set = 0, binding = 3) uniform sampler2D sightMask;
layout(set = 0, binding = 4) uniform sampler2D skyAtlas;
#include "optical_material.glsl"
#include "diffuse_source.glsl"

// The CPU bakes this field once per layout. BoardMesh::materialAt samples the same
// signed lattice, using the same coordinates, bilinear interpolation and zero contour.
layout(std430, set = 0, binding = 2) readonly buffer FloorPattern {
    float samples[floorPatternSide * floorPatternSide];
    vec4 gardenTransform;
    ivec4 gardenBounds;
    vec4 groups[];
} pattern;

float node(ivec2 p) {
    return pattern.samples[p.y * floorPatternSide + p.x];
}

float roughField(vec2 p) {
    vec2 grid = clamp(p / scene.boardSize.xy + 0.5, 0.0, 1.0) * float(floorPatternSide - 1);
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

#include "altar.glsl"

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
    // Push hot molten cracks into HDR so thin lines survive the half-res bloom downsample.
    vec3 ember = mix(vec3(0.14, 0.003, 0.001), vec3(2.8, 0.36, 0.02), heat);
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
                          inout float coating, mat2 grad, bool detail, out bool chartOverride, out vec3 emission) {
    emission = vec3(0.0);
    // Check overrides in the surface's own chart before carrying the garden
    // over a shaft lip or up the bank at the foot of a wall.
    float finish = finishPlain;
    chartOverride = false;
    if (chart != float(surfaceFloor)) {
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
        if (!floorBase && finish == finishPlain) return SurfacePaint(color, vec2(0), 0.65, 0.0, 0.0);
    }
    if (!floorBase)
        return gardenPaint(point, finish == finishRough ? 1.0 : -1.0, finish == finishCup, grad, detail,
                           finish == finishRough, vec2(0));

    // Blend soil at the fragment. Choose each whole stone at its fixed centre.
    if (chart != float(surfaceFloor)) point = localPosition.xy;
    float edge = -1.0;
    bool keepStone = false;
    vec2 center = point, soilSlope = vec2(0);
    if (detail) center = stoneCenter(point, soilSlope);
    finish = distance(point, scene.markers[1].xy) < scene.cup.x ? finishCup : finishSmooth;
    if (finish == finishSmooth && scene.floorFinish.z > 0.5) {
        edge = gravelEdge(point);
        keepStone = detail && roughField(center) > 0.0;
    }
    for (int i = 0; i < scene.materialRegions.length(); ++i) {
        vec4 region = scene.materialRegions[i];
        if (region.w != float(surfaceFloor) || region.z <= 0.0) continue;
        vec4 paint = scene.regionAppearance[i];
        if (finish == finishSmooth && (paint.w == finishSmooth || paint.w == finishRough)) {
            // Union a gravel disk or subtract a smooth disk. Last override wins.
            float d = (region.z - distance(point, region.xy)) / scene.floorFinish.w;
            edge = paint.w == finishRough ? max(edge, d) : min(edge, -d);
            edge = clamp(edge, -1.0, 1.0);
            if (detail && distance(center, region.xy) <= region.z) keepStone = paint.w == finishRough;
        } else if (distance(point, region.xy) <= region.z) {
            color = paint.rgb;
            finish = paint.w == finishRough ? finishSmooth : paint.w;
            edge = paint.w == finishRough ? 1.0 : -1.0;
            keepStone = paint.w == finishRough;
        }
    }
    // Build the altar on the terrain itself. A single outline governs all floor
    // finishes and the reflected-light pass, even across authored gravel disks.
    int site = chart == float(surfaceFloor) ? altarAt(point) : -1;
    float coverage = 0.0, shade = 1.0;
    SurfacePaint slab;
    if (site >= 0) {
        vec3 pad = scene.markers[site].xyz;
        vec2 marker = (point - pad.xy) / pad.z;
        vec2 p = marker;
        float d = altarEdge(site, p);
        float relief = altarRelief(site, p);
        float footprint = max(length(grad[0]), length(grad[1])) / pad.z;
        float aa = clamp(footprint, 0.006, 0.08);
        float jointShade = 1.0;
        if (detail && d > -0.10) {
            p = carvingHit(site, p, relief, footprint, jointShade);
            d = altarEdge(site, p);
        }
        coverage = smoothstep(-aa, aa, d);
        if (coverage > 0.0) {
            bool cup = finish == finishCup && !(site == 1 && length(p) >= altarChannelRadius(1) - altarChannelHalf(1));
            slab = altarStone(site, p, grad / pad.z, relief, footprint, cup, detail, emission);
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
    float elevation = clamp(z / scene.boardSize.z, -1.0, 1.0);
    return color * (vec3(1.0) + vec3(0.17, 0.115, 0.052) * elevation);
}

#include "indirect_light.glsl"
#include "lava_light.glsl"

// Screen-linear barycentrics divided by their gradients give perpendicular
// distances in pixels, independent of camera tilt or triangle orientation.
vec2 wireCoverage() {
    vec3 b = vec3(triangleCoord, 1.0 - triangleCoord.x - triangleCoord.y);
    vec3 dx = dFdx(b), dy = dFdy(b);
    vec3 altitude = inversesqrt(max(dx * dx + dy * dy, vec3(1e-16)));
    vec3 d = b * altitude;
    float width = clamp(scene.skyOffset.w / 1250.0, 0.90, 1.60);
    float edge = min(d.x, min(d.y, d.z)) / width;
    // Fade subpixel slivers so dense bevels keep their texture.
    float shortest = min(altitude.x, min(altitude.y, altitude.z)) / width;
    float strength = mix(0.09, 0.86, smoothstep(0.65, 8.0, shortest));
    return strength * (1.0 - smoothstep(vec2(0.45, 0.05), vec2(1.65, 0.90), vec2(edge)));
}

void main() {
    int mode = int(draw.options.x);
    int surface = int(draw.options.y);
    if (mode == drawSky) { pixel = vec4(nightSky(), 0.0); return; }
    bool shaft = surface == surfaceHole;
    bool lava = surface == surfaceLava;
    bool innerWall = surface == surfaceInnerWall || surface == surfaceWallTop;
    bool sideX = surface == surfaceWest || surface == surfaceEast;
    bool sideY = surface == surfaceSouth || surface == surfaceNorth;
    bool wall = sideX || sideY || innerWall;
    vec2 sight = vec2(1.0, 0.0);
    // The ball and beacons use only ordinary depth occlusion.
    if (mode != drawBeacon && mode != drawFootball) {
        sight = sightAt(localPosition.xy);
        if (mode == drawLavaGlow) {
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
    bool wire = scene.wireframe > 0.0 && mode != drawBeacon;
    vec2 lines = wire ? wireCoverage() : vec2(0);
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
    vec3 color = mode == drawFootball ? football(normalize(localDirection)) : draw.color.rgb;
    if (mode != drawBeacon) {
        bool ball = mode == drawFootball;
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
        if (mode == drawLit || mode == drawFloor) {
            // The gradients were taken before any fragment could exit in the fog.
            bool floorBase = mode == drawFloor || coating > 0.0;
            SurfacePaint paint = surfacePaint(materialPoint, draw.options.y, color, floorBase,
                                              coating, floorBase ? groundGrad : mat2(dx, dy), true,
                                              chartOverride, markerEmission);
            if (wall && coating > 0.0) bankPaint(paint, footprint);
            color = paint.color;
            lawn = paint.lawn;
            bool coated = shaft || (wall && coating > 0.0);
            roughness = shaft ? mix(roughness, paint.roughness, coating) : paint.roughness;
            vec2 slope = paint.slope;
            vec3 perturbation = vec3(slope, 0);
            if (!coated && sideX) perturbation = vec3(0, slope);
            if (!coated && sideY) perturbation = vec3(slope.x, 0, slope.y);
            normal = normalize(normal - mat3(draw.model) * perturbation * (shaft ? coating : 1.0));
        }
        if ((mode == drawFloor && surface == surfaceFloor) || coating > 0.0) {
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
            if (shaft && coating < 1.0) {
                float depth = localPosition.z - scene.boardSize.w;
                float heat = lavaHeat(localPosition.xy);
                float flash = impactGlow(localPosition.xy);
                float up = 1.0 - smoothstep(0.0, 1.15, depth);
                // Warm diffuse upwelling light from the molten pool onto the lower basalt shaft wall.
                color += (1.0 - coating) * up * up *
                         (vec3(0.42, 0.068, 0.008) * (0.35 + 0.65 * heat) +
                          vec3(1.10, 0.24, 0.025) * flash);
            }
        }
    }
    if (wire) {
        color = mix(color, vec3(0.002, 0.008, 0.016), 0.78 * lines.x);
        color = mix(color, vec3(0.20, 0.94, 1.0), 0.93 * lines.y);
    }
    if (sight.x < 1.0)
        color = seenColor(color, sight) + nightSky() * (1.0 - sight.x - sight.y);
    if (mode == drawBeacon) {
        float lit = smoothstep(0.36, 0.60, draw.color.a);
        if (materialPoint.y > 0.5) {
            // Radial glowing base core fills the centre so the beacon never reads as a hollow ring.
            float r = clamp(length(localPosition.xy), 0.0, 1.0);
            float core = pow(1.0 - r, 1.55);
            vec3 coreColor = mix(color, vec3(1.0), 0.30 * core * lit) * mix(1.08, 1.65, lit);
            float opacity = clamp(draw.color.a * core * 1.15, 0.0, 0.80);
            pixel = vec4(coreColor, opacity);
            return;
        }
        // Soft-edged volumetric cone: readable in daylight and luminous in dark fog.
        vec3 n = normalize(worldNormal);
        vec3 v = normalize(scene.eye.xyz - worldPosition);
        vec3 axis = normalize(mat3(draw.model) * vec3(0.0, 0.0, 1.0));
        float topDown = abs(dot(axis, v));
        float edge = smoothstep(0.0, 0.55, abs(dot(n, v)));
        float radial = edge * (1.0 - 0.65 * smoothstep(0.72, 0.98, topDown));
        float h = clamp(localPosition.z, 0.0, 1.0);
        float hFade = smoothstep(0.0, 0.05, h) * pow(1.0 - h, 1.05);
        vec3 beamColor = mix(color, vec3(1.0), 0.18 * radial * lit) * mix(1.08, 1.55, lit);
        float opacity = clamp(draw.color.a * radial * hFade * 1.15, 0.0, 0.78);
        pixel = vec4(beamColor, opacity);
        return;
    }
    // All opaque surfaces, including the ball, expose direct visibility to the
    // refraction pass.
    pixel = vec4(color, sight.x);
}
