// One carving per design in the garden atlas. The distance channels use
// the same distorted outline as the stones, including all four arrowheads.
const float altarTau = 6.2831853;

// All checkpoints share one design.
int altarKind(int site) {
    return min(site, firstCheckpointSite);
}

int altarAt(vec2 point) {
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

// Positive inside, in pad radii. Placement always reads the unfiltered layout.
float altarEdge(int site, vec2 p) {
    return (textureLod(garden, vec3(p / altarSpan + 0.5, altarOutlineLayer), 0.0)[altarKind(site)] * 255.0 - 128.0) / altarEdgeScale;
}

bool clearOfAltar(vec2 center) {
    int site = altarAt(center);
    if (site < 0) return true;
    float radius = scene.altars[site].radius;
    // Include the antialiased silhouette and the pebble's contact shadow.
    return altarEdge(site, (center - scene.altars[site].center) / radius) * radius < -1.2 * scene.gravelRadius;
}

// Everything that differs between the three designs except their colors. Lengths are in pad radii.
struct AltarDesign {
    float channelRadius;
    float channelHalfWidth;
    float runeRadius;
    float runeHalfHeight;
    int gemCount;
    float sandstone;  // Share of sandstone in the granite.
    float arrowGap;   // Middle of the gap between the rim and the arrows.
};

AltarDesign altarDesign(int kind) {
    if (kind == startSite)
        return AltarDesign(startChannelRadius, startChannelHalfWidth, startRuneRadius, startRuneHalfHeight,
                           48, 0.30, 1.155);
    if (kind == goalSite)
        return AltarDesign(goalChannelRadius, goalChannelHalfWidth, goalRuneRadius, goalRuneHalfHeight,
                           72, 0.88, 1.25);
    return AltarDesign(checkpointChannelRadius, checkpointChannelHalfWidth, checkpointRuneRadius,
                       checkpointRuneHalfHeight, 48, 0.28, 1.155);
}

// Repeatable integer hash in [0, 1] for per-gem irregularity without vendor sin() drift.
float jewelHash(uint kind, uint id, uint salt) {
    uint x = (id * 0x9E3779B1u) ^ (kind * 0x85EBCA77u) ^ (salt * 0xC2B2AE3Du);
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return float(x & 0xFFFFu) / 65535.0;
}

float jewelBoundary(uint kind, int index, int count) {
    int wrapped = ((index % count) + count) % count;
    return float(index) + 0.24 * (jewelHash(kind, uint(wrapped), 1u) * 2.0 - 1.0);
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

JewelPlacement jewelAt(int kind, vec2 p, AltarDesign design) {
    int count = design.gemCount;
    uint uk = uint(kind);
    float stepA = altarTau / float(count);
    float cw = mod(atan(p.x, p.y), altarTau);
    float pos = cw / stepA;
    int baseIdx = clamp(int(floor(pos)), 0, count - 1);
    float b0 = jewelBoundary(uk, baseIdx, count);
    float b1 = jewelBoundary(uk, baseIdx + 1, count);
    int idx = baseIdx;
    float lo = b0, hi = b1;
    if (pos < b0) {
        idx = baseIdx - 1;
        lo = jewelBoundary(uk, baseIdx - 1, count);
        hi = b0;
    } else if (pos >= b1) {
        idx = baseIdx + 1;
        lo = b1;
        hi = jewelBoundary(uk, baseIdx + 2, count);
    }
    uint stoneId = uint(((idx % count) + count) % count);

    float span = (hi - lo) * stepA * design.channelRadius;
    float along = (pos - 0.5 * (lo + hi)) * stepA * design.channelRadius;
    return JewelPlacement(stoneId, span, along);
}

// Small faceted stones seated in a centred recessed channel with dark grout between pieces.
JewelSample sampleJewels(int kind, vec2 p, float aa) {
    JewelSample outSample = JewelSample(0.0, 0.0, 0.0, vec3(0.0), vec2(0.0), 0.88);
    AltarDesign design = altarDesign(kind);
    float band = design.channelRadius;
    float chanHalf = design.channelHalfWidth;
    float r = length(p);
    float dr = r - band;
    if (abs(dr) > chanHalf + 0.008) return outSample;
    outSample.channel = 1.0 - smoothstep(chanHalf - 0.004, chanHalf + 0.003, abs(dr));
    if (outSample.channel <= 0.0) return outSample;

    JewelPlacement placement = jewelAt(kind, p, design);
    uint uk = uint(kind), stoneId = placement.id;
    float span = placement.span, s = placement.along;
    float hW = jewelHash(uk, stoneId, 2u);
    float hOff = jewelHash(uk, stoneId, 3u);
    float hGap = jewelHash(uk, stoneId, 4u);
    float hTiltA = jewelHash(uk, stoneId, 5u);
    float hTiltB = jewelHash(uk, stoneId, 6u);
    float hTint = jewelHash(uk, stoneId, 7u);
    float hVal = jewelHash(uk, stoneId, 8u);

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

    vec3 lowCol, highCol;
    if (kind == startSite) {
        lowCol = linearRgb(startGemDark);
        highCol = linearRgb(startGemBright);
    } else if (kind == goalSite) {
        lowCol = linearRgb(goalGemDark);
        highCol = linearRgb(goalGemBright);
    } else {
        lowCol = linearRgb(checkpointGemDark);
        highCol = linearRgb(checkpointGemBright);
    }
    float crownTone = mix(0.84, 1.08, 1.0 - smoothstep(0.45, 0.95, tableEdge));
    outSample.color = mix(lowCol, highCol, hTint) * mix(0.80, 1.18, hVal) * crownTone;
    outSample.roughness = mix(0.24, 0.15, hVal);
    return outSample;
}

// Look up the carved Elder Futhark glyph for the 30-degree slot containing p.
vec4 sampleRune(int site, vec2 p, float footprint, out vec2 rad, out vec2 tanDir, out int slot) {
    rad = vec2(0.0, 1.0);
    tanDir = vec2(1.0, 0.0);
    slot = -1;
    int kind = altarKind(site);
    float r = length(p);
    AltarDesign design = altarDesign(kind);
    float rMid = design.runeRadius;
    float hh = design.runeHalfHeight;
    if (abs(r - rMid) > 1.50 * hh) return vec4(0.0, 0.0, 0.5, 0.5);

    float cw = mod(atan(p.x, p.y), altarTau);
    slot = clamp(int(floor(cw * (float(runeSlotCount) / altarTau))), 0, runeSlotCount - 1);
    float a = (float(slot) + 0.5) * (altarTau / float(runeSlotCount));
    rad = vec2(sin(a), cos(a));
    tanDir = vec2(cos(a), -sin(a));
    float gx = dot(p, tanDir) / hh;
    float gy = (dot(p, rad) - rMid) / hh;
    if (abs(gx) > 0.94 || abs(gy) > 1.48) return vec4(0.0, 0.0, 0.5, 0.5);

    uint word = scene.altars[site].runes[slot / runeGlyphsPerWord];
    uint glyph = (word >> (uint(runeBitsPerGlyph) * uint(slot % runeGlyphsPerWord))) & ((1u << uint(runeBitsPerGlyph)) - 1u);
    vec2 cellOrigin = vec2(float(glyph & 7u), float(glyph >> 3)) * vec2(0.125, 0.25);
    vec2 localUV = vec2(0.5 + gx * (runeAtlasScale / 64.0), 0.5 + gy * (runeAtlasScale / 128.0));
    vec2 uv = cellOrigin + localUV * vec2(0.125, 0.25);
    float lod = clamp(log2(max(footprint * runeAtlasScale / hh, 1e-4)), 0.0, 3.0);
    return textureLod(garden, vec3(uv, runeLayer), lod);
}

// Dramatic ignition envelope: dim -> bright white-hot peak flare -> clear dip -> steady glow.
float waveEnvelope(float u) {
    float up1 = smoothstep(0.0, 0.24, u);
    float dip = smoothstep(0.24, 0.58, u);
    float up2 = smoothstep(0.58, 1.00, u);
    return mix(mix(2.60 * up1, 0.36, dip), 0.72, up2);
}

// The step down to the small arrow stones falls in the gap outside the rim.
// Scale the bevel normals and their shadows together, leaving the inlay intact.
float altarRelief(int site, vec2 p) {
    float gap = altarDesign(altarKind(site)).arrowGap;
    // Keep height, normals and the reach of the cast shadow in the same scale.
    return mix(1.45, 0.78, smoothstep(gap - 0.035, gap + 0.035, length(p)));
}

// The foundation and approach are in the shared mesh. Sample only the baked
// slab height inside the parallax loop; runes and jewels evaluate once after it.
float carvingHeight(int site, vec2 p, float lod) {
    return textureLod(garden, vec3(p / altarSpan + 0.5, altarHeightLayer), lod)[altarKind(site)];
}

vec2 carvingHit(int site, vec2 p, float relief, float footprint, vec3 surfaceNormal, vec3 viewDir,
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
    float previous = 1.0 - carvingHeight(site, top, lod);
    float travel = 1.0;
    const int steps = 12;
    for (int i=1; i<=steps; ++i) {
        float t = float(i) / float(steps);
        float gap = 1.0 - carvingHeight(site, top + t * ray, lod) - t;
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
            float above = carvingHeight(site, hit + t * sun, lod) - (1.0 - travel * (1.0 - t));
            shade = min(shade, 1.0 - 0.74 * smoothstep(0.015, 0.22, above));
        }
    }
    return hit;
}

// The slab casts a short soft shadow onto the surrounding soil. Moving the
// lookup towards the sun places the shadow on the opposite side of each stone.
float altarShade(int site, vec2 p, float edge, float relief) {
    vec3 sun = mat3(scene.worldToBoard) * scene.lightDirection;
    vec2 offset = 0.065 * relief * sun.xy / max(0.42, sun.z);
    float shade = smoothstep(-0.038, 0.025, altarEdge(site, p + offset));
    return (1.0 - 0.46 * smoothstep(-0.095 * relief, 0.0, edge)) * (1.0 - 0.62 * shade);
}

// Fine, close-set tesserae cover the braking material of the cup. Their scale
// stays fixed as its coarseness changes the relief and sheen.
void cupMosaic(inout SurfacePaint stone, vec2 p, mat2 grad) {
    float coarseness = materials.looks[scene.cupMaterial].coarseness;
    float r = length(p);
    float settle = 1.0 - smoothstep(goalSettleRadius - 0.015, goalSettleRadius + 0.012, r);
    vec4 tile = textureGrad(garden, vec3(p / 0.73, fieldstoneLayer), grad[0] / 0.73, grad[1] / 0.73);
    if (r < goalSettleRadius + 0.025) {
        vec4 inner = textureGrad(garden, vec3(p / 0.52, fieldstoneLayer), grad[0] / 0.52, grad[1] / 0.52);
        tile = mix(tile, inner, settle);
    }
    float face = smoothstep(0.015, 0.15, tile.r);
    stone.color *= (0.52 + 0.48 * face) * (0.78 + 0.44 * tile.a);
    // Distinguish the capture zone by deeper warm tone and finer tesserae.
    stone.color *= mix(vec3(1.0), vec3(0.84, 0.68, 0.46), settle);
    stone.slope += mix(0.06, 0.36, coarseness) * (1.0 - face) * (tile.gb * 255.0 - 128.0) / 127.0;
    stone.roughness = mix(0.52, 0.96, coarseness);
}

// Apply the faceted jewelled joint; light it from within and spill soft glow
// onto the bevelled channel lips while the ball is in capture range.
void applyAltarChannel(inout SurfacePaint paint, inout vec3 emission, int site, int kind, vec2 p,
                       float footprint, bool goalComplete, float goalBreath, float zoneLit, float pulse) {
    AltarDesign design = altarDesign(kind);
    float chanHalf = design.channelHalfWidth;
    float dr = abs(length(p) - design.channelRadius);
    JewelSample gem = sampleJewels(kind, p, max(footprint, 0.003));
    if (gem.channel > 0.0) {
        vec3 grout = paint.color * 0.42;
        paint.color = mix(paint.color, grout, gem.channel);
        paint.roughness = mix(paint.roughness, 0.90, gem.channel);
        if (gem.cover > 0.0) {
            paint.color = mix(paint.color, gem.color, gem.cover);
            paint.slope = mix(paint.slope, gem.slope, gem.cover);
            paint.roughness = mix(paint.roughness, gem.roughness, gem.cover);
        }
    }
    if ((zoneLit > 0.0 || goalComplete) && site != startSite && dr < chanHalf + 0.095) {
        vec3 gemTint = site == goalSite ? linearRgb(goalGemGlow) : linearRgb(checkpointGemGlow);
        float gemLevel = goalComplete ? mix(0.85, 2.10, goalBreath) : zoneLit;
        float gemBoost = 1.0 + 0.45 * max(pulse, 0.0);
        if (gem.channel > 0.0) {
            vec3 hotGem = mix(gemTint, vec3(1.0), 0.28 * gem.cover);
            float innerGlow = mix(0.26, 1.0, gem.cover) * gem.channel * min(gemLevel, 1.0);
            paint.color = mix(paint.color, hotGem * 0.90, 0.45 * innerGlow);
            emission += hotGem * (1.35 * gem.cover + 0.16) * gem.channel * gemLevel * gemBoost;
        }
    }
}

// Apply carved Elder Futhark glyphs and the dramatic whole-rune clockwise capture wave.
void applyAltarRunes(inout SurfacePaint paint, inout vec3 emission, int site, int kind, vec2 p,
                     float relief, float footprint, bool detail, bool goalComplete, float goalBreath,
                     float pulse) {
    vec2 rad, tanDir;
    int slot;
    vec4 rune = sampleRune(site, p, footprint, rad, tanDir, slot);
    if (slot < 0 || (rune.r <= 0.0 && rune.g <= 0.0)) return;

    float groove = rune.g;
    float dist = (1.0 - rune.r) * runeHaloReach;
    float aaGlyph = clamp(footprint / altarDesign(kind).runeHalfHeight, 0.006, 0.075);
    // Darken the recessed V-cut, polish its walls so even inactive runes glint in the sun.
    paint.color *= mix(1.0, 0.26, groove);
    paint.roughness = mix(paint.roughness, 0.16, groove);
    if (detail) {
        vec2 gSlope = (rune.ba * 255.0 - 128.0) * (relief / 68.0);
        paint.slope += tanDir * gSlope.x + rad * gSlope.y;
    }
    float progress = scene.altars[site].progress;
    const float span = 4.2;
    float u = progress >= 1.0 ? 1.0
            : progress <= 0.0 ? 0.0
            : clamp((progress * (float(runeSlotCount) + span) - float(slot)) / span, 0.0, 1.0);
    const float steadyGlow = 0.72;
    float env = progress >= 1.0 ? steadyGlow : progress <= 0.0 ? 0.0 : waveEnvelope(u);
    float blendT = clamp(env / steadyGlow, 0.0, 1.0);

    float glow = 0.0;
    float flare = 0.0;
    float extraCoreWhite = 0.0;
    vec3 glyphTint = scene.altars[startSite].tint;
    if (site == startSite) {
        // Start glows only while it is still the active respawn point.
        bool startActive = scene.altars[startSite].highlight > 0.0;
        if (startActive) {
            // Keep a bright ice-white spine inside a crisp sapphire halo so it reads as light without washing the stone.
            glow = 1.38;
            extraCoreWhite = 0.34;
        } else {
            paint.color = mix(paint.color, glyphTint * 0.45, 0.40 * groove);
        }
    } else if (site == goalSite) {
        // Goal: quiet gilded waiting inlay -> dramatic gold wave -> softly breathing emerald runes.
        vec3 dimGold = linearRgb(waitingGoalRuneColor);
        vec3 litGold = scene.altars[goalSite].tint;
        paint.color = mix(paint.color, dimGold * 0.65, 0.26 * groove);
        float baseGlow = goalComplete ? mix(0.90, 2.25, goalBreath) : mix(0.08, steadyGlow, blendT);
        float waveSurge = goalComplete ? 0.0 : max(env - steadyGlow, 0.0);
        glow = max(0.08, baseGlow + waveSurge + (goalComplete ? 1.15 * pulse : 0.0));
        flare = waveSurge / 1.88 + (goalComplete ? max(pulse, 0.0) + 0.48 * goalBreath : 0.0);
        glyphTint = mix(dimGold, litGold, goalComplete ? 1.0 : blendT);
    } else {
        // Checkpoint: unvisited dark or visited readable violet -> lighter icy blue flare-dip-lock wave.
        bool visited = scene.altars[site].highlight > 0.0;
        vec3 dimViolet = linearRgb(visitedRuneColor);
        vec3 activeBlue = linearRgb(activeCheckpointColor);
        if (visited)
            paint.color = mix(paint.color, dimViolet * 0.95, 0.62 * groove * (1.0 - blendT));
        float lowerGlow = visited ? 0.30 : 0.0;
        float activePulse = progress >= 1.0 ? 1.15 * pulse : 0.0;
        float waveSurge = progress < 1.0 ? max(env - steadyGlow, 0.0) : 0.0;
        glow = max(lowerGlow, mix(lowerGlow, steadyGlow, blendT) + waveSurge + activePulse);
        flare = waveSurge / 1.88 + max(activePulse, 0.0);
        glyphTint = visited ? mix(dimViolet, activeBlue, blendT) : activeBlue;
    }
    if (glow <= 0.0) return;

    float flareAmt = clamp(flare, 0.0, 1.0);
    float activeGlow = smoothstep(0.18, 0.62, glow);
    // Drive true HDR emission strictly from the carved V-cut groove so
    // post-process bloom spills optical light across neighbouring stone and the ball.
    float cut = max(groove, (1.0 - smoothstep(0.080, 0.185 + aaGlyph, dist)) *
                                smoothstep(0.012, 0.048, footprint));
    float spine = cut * cut;
    float whiteMix = max((0.08 + 0.55 * flareAmt) * activeGlow, extraCoreWhite);
    vec3 coreColor = mix(glyphTint, vec3(1.0), whiteMix * (0.20 + 0.80 * spine));
    // Keep the glossy inlaid sheen inside the recessed cut; light comes from HDR emission.
    paint.roughness = mix(paint.roughness, 0.16, cut);
    float cutEmit = (0.85 * cut + (1.45 + 0.35 * extraCoreWhite) * spine) * glow;
    emission += coreColor * cutEmit;
}

SurfacePaint altarStone(int site, vec2 p, mat2 grad, float relief, float footprint, bool cup,
                        bool detail, out vec3 emission) {
    emission = vec3(0.0);
    int kind = altarKind(site);
    vec4 slab = textureGrad(garden, vec3(p / altarSpan + 0.5, altarStoneLayer + kind),
                            grad[0] / altarSpan, grad[1] / altarSpan);
    vec4 rock = textureGrad(garden, vec3(p * 0.77 + scene.altars[site].center, stoneGrainLayer),
                            grad[0] * 0.77, grad[1] * 0.77) - 0.5;
    vec3 granite = masonryAlbedo(true);
    vec3 sandstone = masonryAlbedo(false);
    vec3 stone = mix(granite, sandstone, altarDesign(kind).sandstone);
    float grain = dot(rock.rgb, vec3(0.38, 0.25, 0.33));
    vec3 color = stone * (1.0 + grain) * slab.r + 0.034 * smoothstep(0.15, 0.32, rock.a);
    vec2 slope = (slab.ba * 255.0 - 128.0) * (relief / 104.0) + rock.ba * 0.19;
    SurfacePaint paint = SurfacePaint(color, slope, 0.73, 0.0, 0.0);
    if (cup) cupMosaic(paint, p, grad);

    float captureState = scene.altars[site].capture;
    float zoneLit = clamp(captureState, altarCaptureIdle, altarCaptureHolding);
    bool goalComplete = site == goalSite && captureState >= (altarCaptureHolding + altarCaptureComplete) * 0.5;
    // Symmetrical exponential cusp (~3.6 s period): long steady glow, brief bright bloom peak, smooth return.
    float breathPhase = fract(scene.seconds / 3.6);
    float goalBreath = goalComplete ? exp(-11.0 * abs(breathPhase - 0.5)) : 0.0;
    float pulse = scene.altars[site].pulse;
    vec3 sitePulseTint = site == goalSite ? scene.altars[goalSite].tint : linearRgb(activeCheckpointColor);
    if (pulse != 0.0) {
        // Subtle whole-stone pulse across the entire altar pad and arrows on completion.
        float radialFade = mix(1.0, 0.58, smoothstep(0.45, 1.65, length(p)));
        paint.color *= 1.0 + 0.24 * pulse * radialFade;
        emission += sitePulseTint * (0.20 * max(pulse, 0.0) * radialFade);
    }

    applyAltarChannel(paint, emission, site, kind, p, footprint, goalComplete, goalBreath, zoneLit, pulse);
    applyAltarRunes(paint, emission, site, kind, p, relief, footprint, detail, goalComplete, goalBreath, pulse);

    // The glazed inserts of the four arrows.
    vec3 insert = scene.altars[site].tint;
    paint.color = mix(paint.color, insert * (1.0 + grain), slab.g);
    paint.roughness = mix(paint.roughness, 0.31, slab.g);
    return paint;
}
