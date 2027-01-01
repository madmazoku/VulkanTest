#ifndef VULKANTEST_ALTAR_PARTS_GLSL
#define VULKANTEST_ALTAR_PARTS_GLSL

#include "garden.glsl"

// What the start, the goal and the checkpoints are made of. Each has a file of its own that chooses
// the sizes and colors of these parts and how they shine.
const float altarTau = 6.2831853;

// The look of an altar at rest. Lengths are in pad radii, colors are linear.
struct AltarDesign {
    int artwork;        // Layer and channel of the baked carving. The irregularity of the gems depends on it, too.
    float sandstone;    // Share of sandstone in the granite.
    float arrowGap;     // Middle of the gap between the rim and the arrows.
    float channelRadius;
    float channelHalfWidth;
    int gemCount;
    vec3 gemDark;
    vec3 gemBright;
    float runeRadius;
    float runeHalfHeight;
};

// The light of an altar at one of its runes.
struct AltarLight {
    vec3 pulseTint;      // Of the whole stone.
    vec3 gemTint;
    float gemGlow;
    vec3 runeTint;
    float runeGlow;
    float runeFlare;     // From 0 to 1, turns the light white.
    float runeWhiteness; // The least share of white.
    vec3 runeStain;      // Paint of a rune that does not shine.
    float runeStained;   // Share of this paint.
};

// Repeatable integer hash in [0, 1] for per-gem irregularity without vendor sin() drift.
float jewelHash(uint seed, uint id, uint salt) {
    uint x = (id * 0x9E3779B1u) ^ (seed * 0x85EBCA77u) ^ (salt * 0xC2B2AE3Du);
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return float(x & 0xFFFFu) / 65535.0;
}

float jewelBoundary(uint seed, int index, int count) {
    int wrapped = ((index % count) + count) % count;
    return float(index) + 0.24 * (jewelHash(seed, uint(wrapped), 1u) * 2.0 - 1.0);
}

struct JewelSample {
    float channel;
    float cover;
    float height;
    vec3 color;
    vec2 slope;
    float roughness;
};

// The stone whose angular sector contains the sample.
struct JewelPlacement {
    uint id;
    float span;
    float along;
};

JewelPlacement jewelAt(AltarDesign design, vec2 p) {
    int count = design.gemCount;
    uint seed = uint(design.artwork);
    float stepA = altarTau / float(count);
    float cw = mod(atan(p.x, p.y), altarTau);
    float pos = cw / stepA;
    int baseIdx = clamp(int(floor(pos)), 0, count - 1);
    float b0 = jewelBoundary(seed, baseIdx, count);
    float b1 = jewelBoundary(seed, baseIdx + 1, count);
    int idx = baseIdx;
    float lo = b0, hi = b1;
    if (pos < b0) {
        idx = baseIdx - 1;
        lo = jewelBoundary(seed, baseIdx - 1, count);
        hi = b0;
    } else if (pos >= b1) {
        idx = baseIdx + 1;
        lo = b1;
        hi = jewelBoundary(seed, baseIdx + 2, count);
    }
    uint stoneId = uint(((idx % count) + count) % count);

    float span = (hi - lo) * stepA * design.channelRadius;
    float along = (pos - 0.5 * (lo + hi)) * stepA * design.channelRadius;
    return JewelPlacement(stoneId, span, along);
}

// Small faceted stones seated in a centred recessed channel with dark grout between pieces.
JewelSample sampleJewels(AltarDesign design, vec2 p, float aa) {
    JewelSample outSample = JewelSample(0.0, 0.0, 0.0, vec3(0.0), vec2(0.0), 0.88);
    float band = design.channelRadius;
    float chanHalf = design.channelHalfWidth;
    float r = length(p);
    float dr = r - band;
    if (abs(dr) > chanHalf + 0.008) return outSample;
    outSample.channel = 1.0 - smoothstep(chanHalf - 0.004, chanHalf + 0.003, abs(dr));
    if (outSample.channel <= 0.0) return outSample;

    JewelPlacement placement = jewelAt(design, p);
    uint seed = uint(design.artwork), stoneId = placement.id;
    float span = placement.span, s = placement.along;
    float hW = jewelHash(seed, stoneId, 2u);
    float hOff = jewelHash(seed, stoneId, 3u);
    float hGap = jewelHash(seed, stoneId, 4u);
    float hTiltA = jewelHash(seed, stoneId, 5u);
    float hTiltB = jewelHash(seed, stoneId, 6u);
    float hTint = jewelHash(seed, stoneId, 7u);
    float hVal = jewelHash(seed, stoneId, 8u);

    float halfW = chanHalf * mix(0.60, 0.80, hW);
    float rOff = (hOff * 2.0 - 1.0) * max(0.0, chanHalf - halfW - 0.0024);
    float halfL = max(0.007, 0.5 * span - mix(0.0040, 0.0074, hGap));
    float t = dr - rOff;

    float corner = min(0.0042, 0.35 * min(halfL, halfW));
    vec2 q = abs(vec2(s, t)) - vec2(halfL, halfW) + corner;
    float gemDist = corner - (length(max(q, 0.0)) + min(max(q.x, q.y), 0.0));
    float cover = smoothstep(-aa, aa, gemDist) * outSample.channel;
    outSample.cover = cover;
    outSample.height = 0.44 * smoothstep(0.0, 0.0065, gemDist) * outSample.channel;
    if (cover <= 0.0) return outSample;

    // Angled table and bezel facets catch moving highlights as the board tilts.
    vec2 u = vec2(s / halfL, t / halfW);
    float phi = (hTiltA - 0.5) * 0.52;
    float cf = cos(phi), sf = sin(phi);
    vec2 uf = mat2(cf, sf, -sf, cf) * u;
    vec2 baseTilt = vec2(hTiltA - 0.5, hTiltB - 0.5) * 0.24;
    float tableEdge = max(abs(uf.x), abs(uf.y));
    vec2 localSlope = baseTilt;
    if (tableEdge > 0.50) {
        vec2 facet = abs(uf.x) > abs(uf.y) ? vec2(sign(uf.x), 0.0) : vec2(0.0, sign(uf.y));
        if (abs(abs(uf.x) - abs(uf.y)) < 0.16)
            facet = normalize(vec2(sign(uf.x), sign(uf.y)));
        localSlope = mix(baseTilt, baseTilt + 0.56 * facet, smoothstep(0.46, 0.62, tableEdge));
    }
    vec2 rad = p / max(r, 1e-5);
    vec2 tanDir = vec2(rad.y, -rad.x);
    float filterScale = 1.0 - smoothstep(0.010, 0.032, aa);
    outSample.slope = (tanDir * localSlope.x + rad * localSlope.y) * filterScale;

    float crownTone = mix(0.84, 1.08, 1.0 - smoothstep(0.45, 0.95, tableEdge));
    outSample.color = mix(design.gemDark, design.gemBright, hTint) * mix(0.80, 1.18, hVal) * crownTone;
    outSample.roughness = mix(0.24, 0.15, hVal);
    return outSample;
}

// The carved Elder Futhark glyph around a point.
struct RuneSample {
    int slot;     // Clockwise from the top. Negative between the glyphs.
    vec4 texel;   // R: distance to the glyph, G: depth of the cut, BA: slopes.
    vec2 radial;  // Axes of the glyph.
    vec2 tangent;
};

RuneSample sampleRune(AltarDesign design, uvec2 runes, vec2 p, float footprint) {
    RuneSample rune = RuneSample(-1, vec4(0.0, 0.0, 0.5, 0.5), vec2(0.0, 1.0), vec2(1.0, 0.0));
    float rMid = design.runeRadius;
    float hh = design.runeHalfHeight;
    if (abs(length(p) - rMid) > 1.50 * hh) return rune;

    float cw = mod(atan(p.x, p.y), altarTau);
    int slot = clamp(int(floor(cw * (float(runeSlotCount) / altarTau))), 0, runeSlotCount - 1);
    float a = (float(slot) + 0.5) * (altarTau / float(runeSlotCount));
    vec2 rad = vec2(sin(a), cos(a));
    vec2 tanDir = vec2(cos(a), -sin(a));
    float gx = dot(p, tanDir) / hh;
    float gy = (dot(p, rad) - rMid) / hh;
    if (abs(gx) > 0.94 || abs(gy) > 1.48) return rune;

    uint word = runes[slot / runeGlyphsPerWord];
    uint glyph = (word >> (uint(runeBitsPerGlyph) * uint(slot % runeGlyphsPerWord))) & ((1u << uint(runeBitsPerGlyph)) - 1u);
    vec2 cellOrigin = vec2(float(glyph & 7u), float(glyph >> 3)) * vec2(0.125, 0.25);
    vec2 localUV = vec2(0.5 + gx * (runeAtlasScale / 64.0), 0.5 + gy * (runeAtlasScale / 128.0));
    vec2 uv = cellOrigin + localUV * vec2(0.125, 0.25);
    float lod = clamp(log2(max(footprint * runeAtlasScale / hh, 1e-4)), 0.0, 3.0);
    vec4 texel = textureLod(garden, vec3(uv, runeLayer), lod);
    if (texel.r <= 0.0 && texel.g <= 0.0) return rune;
    return RuneSample(slot, texel, rad, tanDir);
}

// Dramatic ignition envelope: dim -> bright white-hot peak flare -> clear dip -> steady glow.
float waveEnvelope(float u) {
    float up1 = smoothstep(0.0, 0.24, u);
    float dip = smoothstep(0.24, 0.58, u);
    float up2 = smoothstep(0.58, 1.00, u);
    return mix(mix(2.60 * up1, 0.36, dip), 0.72, up2);
}

// The runes light up clockwise while the ball captures the altar.
const float steadyGlow = 0.72;
struct RuneWave {
    float lit;   // From 0 to 1.
    float surge; // Glow above the steady one while the wave passes.
};

RuneWave runeWave(float progress, int slot) {
    const float span = 4.2;
    if (progress <= 0.0) return RuneWave(0.0, 0.0);
    if (progress >= 1.0) return RuneWave(1.0, 0.0);
    float u = clamp((progress * (float(runeSlotCount) + span) - float(slot)) / span, 0.0, 1.0);
    float glow = waveEnvelope(u);
    return RuneWave(clamp(glow / steadyGlow, 0.0, 1.0), max(glow - steadyGlow, 0.0));
}

// Seat the faceted gems in the channel and light them from within.
void addJewels(inout SurfacePaint paint, inout vec3 emission, JewelSample gem, AltarLight light, float pulse) {
    if (gem.channel <= 0.0) return;
    vec3 grout = paint.color * 0.42;
    paint.color = mix(paint.color, grout, gem.channel);
    paint.roughness = mix(paint.roughness, 0.90, gem.channel);
    if (gem.cover > 0.0) {
        paint.color = mix(paint.color, gem.color, gem.cover);
        paint.slope = mix(paint.slope, gem.slope, gem.cover);
        paint.roughness = mix(paint.roughness, gem.roughness, gem.cover);
    }
    if (light.gemGlow <= 0.0) return;
    float boost = 1.0 + 0.45 * max(pulse, 0.0);
    vec3 hotGem = mix(light.gemTint, vec3(1.0), 0.28 * gem.cover);
    float innerGlow = mix(0.26, 1.0, gem.cover) * gem.channel * min(light.gemGlow, 1.0);
    paint.color = mix(paint.color, hotGem * 0.90, 0.45 * innerGlow);
    emission += hotGem * (1.35 * gem.cover + 0.16) * gem.channel * light.gemGlow * boost;
}

// Cut the rune into the stone and fill the cut with light.
void addRune(inout SurfacePaint paint, inout vec3 emission, RuneSample rune, AltarLight light,
             AltarDesign design, float footprint, float relief, bool detail) {
    if (rune.slot < 0) return;
    float groove = rune.texel.g;
    float dist = (1.0 - rune.texel.r) * runeHaloReach;
    float aaGlyph = clamp(footprint / design.runeHalfHeight, 0.006, 0.075);
    // Darken the recessed V-cut, polish its walls so even inactive runes glint in the sun.
    paint.color *= mix(1.0, 0.26, groove);
    paint.roughness = mix(paint.roughness, 0.16, groove);
    if (detail) {
        vec2 gSlope = (rune.texel.ba * 255.0 - 128.0) * (relief / 68.0);
        paint.slope += rune.tangent * gSlope.x + rune.radial * gSlope.y;
    }
    if (light.runeStained > 0.0)
        paint.color = mix(paint.color, light.runeStain, light.runeStained * groove);
    float glow = light.runeGlow;
    if (glow <= 0.0) return;

    float flareAmt = clamp(light.runeFlare, 0.0, 1.0);
    float activeGlow = smoothstep(0.18, 0.62, glow);
    // Drive true HDR emission strictly from the carved V-cut groove so
    // post-process bloom spills optical light across neighbouring stone and the ball.
    float cut = max(groove, (1.0 - smoothstep(0.080, 0.185 + aaGlyph, dist)) *
                                smoothstep(0.012, 0.048, footprint));
    float spine = cut * cut;
    float whiteMix = max((0.08 + 0.55 * flareAmt) * activeGlow, light.runeWhiteness);
    vec3 coreColor = mix(light.runeTint, vec3(1.0), whiteMix * (0.20 + 0.80 * spine));
    // Keep the glossy inlaid sheen inside the recessed cut; light comes from HDR emission.
    paint.roughness = mix(paint.roughness, 0.16, cut);
    float cutEmit = (0.85 * cut + (1.45 + 0.35 * light.runeWhiteness) * spine) * glow;
    emission += coreColor * cutEmit;
}

#endif
