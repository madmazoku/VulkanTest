// Each tile addresses a contiguous list of nearby pits. Matches LavaLightGrid.
layout(std430, set = 0, binding = 8) readonly buffer LavaLights {
    uvec2 ranges[16 * 16];
    vec4 disks[];
} pits;

// Project a finite patch onto a circular opening. Its footprint shrinks as
// the receiver approaches the opening. Test both ends of the rounded lip.
float throughOpening(vec3 p, vec3 q, vec4 opening, float patchRadius, out vec3 hit) {
    float spread = clamp((p.z - opening.z) / (p.z - q.z), 0.0, 1.0);
    hit = mix(p, q, spread);
    float overlap = opening.w - distance(hit.xy, opening.xy);
    float width = max(0.001, spread * patchRadius);
    return smoothstep(-width, width, overlap);
}

// A lit band of fissures around the pool also faces a falling ball. Treat its
// six sectors as extended lights only inside the shaft. The wall itself uses
// the same radiance with the actual fine-scale fissure pattern.
float veinHeight(float flash) { return 0.85 + 0.5 * min(1.0, flash); }
vec3 veinRadiance(float heat, float flash) {
    return vec3(.44, .016, .002) * (.09 + .91 * heat) + vec3(1.55, .245, .016) * flash;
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
vec3 diskLight(vec4 pit, vec3 p, vec3 n, vec3 eye, OpticalMaterial m, bool ball) {
    float radius = pit.w * scene.contact.z;
    vec3 center = vec3(pit.xy, scene.boardSize.w);
    vec3 delta = center - p;
    float d = length(delta.xy);
    bool inShaft = ball && p.z < pit.z && d <= radius;
    if (!inShaft && dot(delta, n) + radius * length(n.xy) <= 0.0) return vec3(0.0);
    float range = scene.contact.w * pit.w;
    float fade = 1.0 - smoothstep(0.75 * range, range, d);
    if (fade <= 0.0) return vec3(0.0);

    vec4 throat = vec4(pit.xyz, radius);
    vec4 rim = pit;
    if (d > pit.w) {
        // Just outside the bevel, follow the local slope on the receiver's side.
        vec2 samplePoint = pit.xy - delta.xy * ((pit.w + mapTexel()) / d);
        rim.z = floorHeight(samplePoint, pit.z);
        if (p.z <= rim.z) return vec3(0.0);
    }

    float patchRadius = radius * inversesqrt(7.0);
    float patchArea = patchRadius * patchRadius;
    bool impact = scene.lava.z > 0.0 && distance(pit.xy, scene.lava.xy) <= pit.w;
    vec3 f0 = mix(vec3(dielectricF0), m.baseColor, m.metallic);
    vec3 result = vec3(0.0);
    if (inShaft)
        result = shaftLight(center, radius, p, n, eye, m, f0, impact)
               * smoothstep(0.0, scene.boardSize.z, pit.z - p.z);
    for (int i = 0; i < 7; ++i) {
        vec3 q = center;
        if (i < 6) q.xy += ring[i] * (radius * sqrt(7.0 / 12.0));
        vec3 ray = q - p;
        if (dot(n, ray) <= 0.0) continue;
        float open = sphereVisibility(p, q, ball);
        if (open <= 0.0) continue;
        if (d > radius) {
            vec3 hit;
            float fraction = throughOpening(p, q, throat, patchRadius, hit);
            if (fraction <= 0.0) continue;
            if (d > pit.w) {
                fraction = min(fraction, throughOpening(p, q, rim, patchRadius, hit));
                if (fraction <= 0.0) continue;
                fraction *= pathVisibility(p, hit);
            }
            open *= fraction;
            if (open <= 0.0) continue;
        }

        float heat = lavaHeat(q.xy);
        float flash = impact ? impactGlow(q.xy) : 0.0;
        vec3 emission = vec3(1.0, .078, .006) * (.24 + .76 * heat)
                      + vec3(5.0, .95, .05) * flash;
        result += open * emission * litPatch(m, f0, n, eye, ray, vec3(0,0,1), patchArea);
    }
    return fade * result;
}

vec3 lavaLight(vec3 p, vec3 n, vec3 eye, OpticalMaterial m, bool ball) {
    if (p.z <= scene.boardSize.w || (!ball && n.z >= 1.0)) return vec3(0.0);
    ivec2 tile = clamp(ivec2(16.0 * (p.xy / scene.boardSize.xy + 0.5)), ivec2(0), ivec2(15));
    uvec2 range = pits.ranges[tile.y * 16 + tile.x];
    vec3 color = vec3(0.0);
    for (uint i = 0; i < range.y; ++i)
        color += diskLight(pits.disks[range.x + i], p, n, eye, m, ball);
    return color;
}
