#ifndef VULKANTEST_ALTAR_GLSL
#define VULKANTEST_ALTAR_GLSL

#include "board_parts.glsl"
#include "altar_start.glsl"
#include "altar_goal.glsl"
#include "altar_checkpoint.glsl"
#include "masonry.glsl"

// Where the altars stand on the floor and how their stone is carved.
// The start, the goal and the checkpoints describe themselves in files of their own.
int altarAt(vec2 point) {
    if (!altarsNear) return -1; // BoardDrawing keeps such triangles out of reach.
    int best = -1;
    float nearest = 0.25 * altarSpan * altarSpan;
    for (int i = 0; i < scene.altars.length(); ++i) {
        float radius = scene.altars[i].radius;
        vec2 delta = point - scene.altars[i].center;
        float d2 = dot(delta, delta);
        if (d2 < nearest * radius * radius) {
            best = i;
            nearest = d2 / (radius * radius);
        }
    }
    return best;
}

// These two functions alone know which altar stands where. See startSite in board_constants.h.
AltarDesign altarDesign(int site) {
    if (site == startSite) return startDesign();
    if (site == goalSite) return goalDesign();
    return checkpointDesign();
}

AltarLight altarLight(int site, int runeSlot) {
    AltarData altar = scene.altars[site];
    if (site == startSite) return startLight(altar);
    if (site == goalSite) return goalLight(altar, runeSlot);
    return checkpointLight(altar, runeSlot);
}

// Positive inside, in pad radii. Placement always reads the unfiltered layout.
// The distance uses the same distorted outline as the stones, including all four arrowheads.
float altarEdge(AltarDesign design, vec2 p) {
    return (textureLod(garden, vec3(p / altarSpan + 0.5, altarOutlineLayer), 0.0)[design.artwork] * 255.0 - 128.0) / altarEdgeScale;
}

bool clearOfAltar(vec2 center) {
    int site = altarAt(center);
    if (site < 0) return true;
    float radius = scene.altars[site].radius;
    // Include the antialiased silhouette and the pebble's contact shadow.
    return altarEdge(altarDesign(site), (center - scene.altars[site].center) / radius) * radius < -1.2 * scene.gravelRadius;
}

// The step down to the small arrow stones falls in the gap outside the rim.
// Scale the bevel normals and their shadows together, leaving the inlay intact.
float altarRelief(AltarDesign design, vec2 p) {
    float gap = design.arrowGap;
    // Keep height, normals and the reach of the cast shadow in the same scale.
    return mix(1.45, 0.78, smoothstep(gap - 0.035, gap + 0.035, length(p)));
}

// The foundation and approach are in the shared mesh. Sample only the baked
// slab height inside the parallax loop; runes and jewels evaluate once after it.
float carvingHeight(AltarDesign design, vec2 p, float lod) {
    return textureLod(garden, vec3(p / altarSpan + 0.5, altarHeightLayer), lod)[design.artwork];
}

vec2 carvingHit(AltarDesign design, vec2 p, float relief, float footprint, vec3 surfaceNormal, vec3 viewDir,
                 out float shade) {
    mat3 toBoard = mat3(scene.worldToBoard);
    vec3 n = normalize(surfaceNormal);
    vec3 view = toBoard * viewDir;
    float facing = dot(n, view);
    float depth = altarReliefDepth * relief * smoothstep(0.1, 0.52, facing) *
                  (1.0 - smoothstep(0.025, 0.085, footprint));
    shade = 1.0;
    if (depth <= 0.0) return p;
    float lod = max(0.0, log2(footprint * float(textureSize(garden, 0).x) / altarSpan));
    vec2 ray = (n.xy * facing - view.xy) * (depth / max(0.4, facing));
    // Split the relief around the physical surface so a rolling ball
    // remains in contact with the broad tops and crosses the recessed joints.
    vec2 top = p - 0.44 * ray;
    float previous = 1.0 - carvingHeight(design, top, lod);
    float travel = 1.0;
    const int steps = 12;
    for (int i=1; i<=steps; ++i) {
        float t = float(i) / float(steps);
        float gap = 1.0 - carvingHeight(design, top + t * ray, lod) - t;
        if (gap <= 0.0) {
            travel = t + gap / (float(steps) * max(previous - gap, 1e-6));
            break;
        }
        previous = gap;
    }
    vec2 hit = top + travel * ray;
    if (travel > 0.15) {
        vec3 light = toBoard * scene.lightDirection;
        float cosine = dot(n, light);
        vec2 sun = (light.xy - n.xy * cosine) * (depth * travel / max(0.35, cosine));
        for (int i=1; i<5; ++i) {
            float t = float(i) / 5.0;
            float above = carvingHeight(design, hit + t * sun, lod) - (1.0 - travel * (1.0 - t));
            shade = min(shade, 1.0 - 0.74 * smoothstep(0.015, 0.22, above));
        }
    }
    return hit;
}

// The slab casts a short soft shadow onto the surrounding soil. Moving the
// lookup towards the sun places the shadow on the opposite side of each stone.
float altarShade(AltarDesign design, vec2 p, float edge, float relief) {
    vec3 sun = mat3(scene.worldToBoard) * scene.lightDirection;
    vec2 offset = 0.065 * relief * sun.xy / max(0.42, sun.z);
    float shade = smoothstep(-0.038, 0.025, altarEdge(design, p + offset));
    return (1.0 - 0.46 * smoothstep(-0.095 * relief, 0.0, edge)) * (1.0 - 0.62 * shade);
}

SurfacePaint altarStone(int site, AltarDesign design, vec2 p, mat2 grad, float relief, float footprint,
                        bool mosaic, bool detail, out vec3 emission) {
    emission = vec3(0.0);
    vec4 slab = textureGrad(garden, vec3(p / altarSpan + 0.5, altarStoneLayer + design.artwork),
                            grad[0] / altarSpan, grad[1] / altarSpan);
    vec4 rock = textureGrad(garden, vec3(p * 0.77 + scene.altars[site].center, stoneGrainLayer),
                            grad[0] * 0.77, grad[1] * 0.77) - 0.5;
    vec3 stone = mix(graniteAlbedo, fieldstoneAlbedo, design.sandstone);
    float grain = dot(rock.rgb, vec3(0.38, 0.25, 0.33));
    vec3 color = stone * (1.0 + grain) * slab.r + 0.034 * smoothstep(0.15, 0.32, rock.a);
    vec2 slope = (slab.ba * 255.0 - 128.0) * (relief / 104.0) + rock.ba * 0.19;
    SurfacePaint paint = SurfacePaint(color, slope, 0.73, 0.0, 0.0);
    if (mosaic) cupMosaic(paint, p, grad);

    RuneSample rune = sampleRune(design, scene.altars[site].runes, p, footprint);
    AltarLight light = altarLight(site, rune.slot);
    float pulse = scene.altars[site].pulse;
    if (pulse != 0.0) {
        // Subtle whole-stone pulse across the entire altar pad and arrows on completion.
        float radialFade = mix(1.0, 0.58, smoothstep(0.45, 1.65, length(p)));
        paint.color *= 1.0 + 0.24 * pulse * radialFade;
        emission += light.pulseTint * (0.20 * max(pulse, 0.0) * radialFade);
    }
    addJewels(paint, emission, sampleJewels(design, p, max(footprint, 0.003)), light, pulse);
    addRune(paint, emission, rune, light, design, footprint, relief, detail);

    // The glazed inserts of the four arrows.
    vec3 insert = scene.altars[site].tint;
    paint.color = mix(paint.color, insert * (1.0 + grain), slab.g);
    paint.roughness = mix(paint.roughness, 0.31, slab.g);
    return paint;
}

#endif
