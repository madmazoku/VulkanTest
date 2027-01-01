#ifndef VULKANTEST_LAVA_LIGHT_GLSL
#define VULKANTEST_LAVA_LIGHT_GLSL

#include "indirect_light.glsl"
#include "lava_glow.glsl"

// Project a finite patch onto a circular opening. Its footprint shrinks as
// the receiver approaches the opening. Test both ends of the rounded lip.
float throughOpening(vec3 p, vec3 q, vec4 opening, float patchRadius, out vec3 hit) {
    float spread = clamp((p.z - opening.z) / (p.z - q.z), 0.0, 1.0);
    hit = mix(p, q, spread);
    float overlap = opening.w - distance(hit.xy, opening.xy);
    // The corners of a round pit reach a little beyond its disk.
    float width = max(0.01, spread * patchRadius);
    return smoothstep(-width, width, overlap);
}

// A lit band of fissures around the pool also faces a falling ball. Treat its
// six sectors as extended lights only inside the shaft. The wall itself uses
// the same radiance with the actual fine-scale fissure pattern.
float veinHeight(float flash) { return 0.85 + 0.5 * min(1.0, flash); }
vec3 veinRadiance(float heat, float flash) {
    return vec3(1.45, .09, .006) * (.18 + .82 * heat) + vec3(2.1, .34, .022) * flash;
}

const vec2 ring[6] = vec2[](vec2(1,0), vec2(-1,0), vec2(.5,.8660254),
    vec2(-.5,.8660254), vec2(.5,-.8660254), vec2(-.5,-.8660254));

// Integrate a finite patch with its area divided by pi. Broaden the GGX lobe
// by the patch's angular radius as it approaches the receiving surface.
vec3 litPatch(OpticalMaterial m, vec3 f0, vec3 n, vec3 eye, vec3 ray, vec3 outward, float area) {
    float d2 = dot(ray, ray);
    vec3 light = ray * inversesqrt(max(d2, 1e-8));
    float solidAngle = area / (d2 + area);
    float projected = solidAngle * max(0.0, -dot(outward, light));
    m.roughness = max(m.roughness, sqrt(sqrt(solidAngle)));
    return projected * directLight(m, f0, n, light, eye);
}

vec3 shaftLight(vec3 center, float radius, vec3 p, vec3 n, vec3 eye, OpticalMaterial m,
                vec3 f0, bool impact) {
    vec3 result = vec3(0.0);
    for (int i = 0; i < 6; ++i) {
        vec3 q = center + vec3(radius * ring[i], 0.0);
        float flash = impact ? impactGlow(q.xy) : 0.0;
        float height = veinHeight(flash);
        q.z += 0.5 * height;
        // Mean fissure coverage including the vertical falloff.
        vec3 radiance = 0.12 * veinRadiance(lavaHeat(q.xy), flash);
        result += radiance * litPatch(m, f0, n, eye, q - p, vec3(-ring[i], 0), radius * height / 3.0);
    }
    return result;
}

// Seven equal-area patches, with the ring matching the disk's second moment.
// Give each patch finite angular size so it cannot diverge at contact.
vec3 diskLight(LavaLightDisk pit, vec3 p, vec3 smoothN, vec3 n, vec3 eye, OpticalMaterial m, bool ball) {
    float radius = pit.innerRadius;
    vec3 center = vec3(pit.center, pit.lavaZ);
    vec3 delta = center - p;
    float d = length(delta.xy);
    bool inShaft = ball && p.z < pit.throatZ && d <= pit.reachRadius;
    if (p.z <= pit.lavaZ) return vec3(0.0);
    if (!inShaft && dot(delta, smoothN) + radius * length(smoothN.xy) <= 0.0) return vec3(0.0);
    float range = scene.lavaLightReach * pit.reachRadius;
    float fade = 1.0 - smoothstep(0.75 * range, range, d);
    if (fade <= 0.0) return vec3(0.0);

    vec4 throat = vec4(pit.center, pit.throatZ, radius);
    vec4 rim = vec4(pit.center, pit.throatZ, pit.reachRadius);
    if (d > pit.reachRadius) {
        // Just outside the bevel, follow the local slope on the receiver's side.
        vec2 samplePoint = pit.center - delta.xy * ((pit.reachRadius + mapTexel()) / d);
        rim.z = floorHeight(samplePoint, pit.throatZ);
        if (p.z <= rim.z) return vec3(0.0);
    }

    float patchRadius = radius * inversesqrt(7.0);
    float patchArea = patchRadius * patchRadius;
    bool impact = scene.lavaFlash > 0.0 && pit.pitIndex == scene.lavaImpactPit;
    vec3 f0 = mix(vec3(dielectricF0), m.baseColor, m.metallic);
    vec3 result = vec3(0.0);
    if (inShaft)
        result = shaftLight(center, radius, p, n, eye, m, f0, impact)
               * smoothstep(0.0, 0.4, pit.throatZ - p.z);
    for (int i = 0; i < 7; ++i) {
        vec3 q = center;
        if (i < 6) q.xy += ring[i] * (radius * sqrt(7.0 / 12.0));
        vec3 ray = q - p;
        if (dot(smoothN, ray) <= 0.0 || dot(n, ray) <= 0.0) continue;
        float open = sphereVisibility(p, q, ball);
        if (open <= 0.0) continue;
        // Everything below the throat is inside the shaft already. Its walls follow the contour of
        // the pit, not this disk, so their distance from the center tells nothing.
        if (d > radius && p.z > pit.throatZ) {
            vec3 hit;
            float fraction = throughOpening(p, q, throat, patchRadius, hit);
            if (fraction <= 0.0) continue;
            if (d > pit.reachRadius) {
                fraction = min(fraction, throughOpening(p, q, rim, patchRadius, hit));
                if (fraction <= 0.0) continue;
                fraction *= pathVisibility(p, hit);
            }
            open *= fraction;
            if (open <= 0.0) continue;
        }

        float heat = lavaHeat(q.xy);
        float flash = impact ? impactGlow(q.xy) : 0.0;
        vec3 emission = vec3(2.8, .34, .02) * (.28 + .72 * heat)
                      + vec3(5.0, .95, .05) * flash;
        result += open * emission * litPatch(m, f0, n, eye, ray, vec3(0,0,1), patchArea);
    }
    return fade * result;
}

vec3 lavaLight(vec3 p, vec3 smoothN, vec3 n, vec3 eye, OpticalMaterial m, bool ball) {
    if (!ball && smoothN.z >= 0.9999) return vec3(0.0);
    uvec2 range = pitRange(p.xy);
    vec3 color = vec3(0.0);
    for (uint i = 0; i < range.y; ++i) {
        LavaLightDisk pit = pits.disks[range.x + i];
        color += diskLight(pit, p, smoothN, n, eye, m, ball);
    }
    return color;
}

#endif
