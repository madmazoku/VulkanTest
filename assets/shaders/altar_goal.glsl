#ifndef VULKANTEST_ALTAR_GOAL_GLSL
#define VULKANTEST_ALTAR_GOAL_GLSL

#include "altar_parts.glsl"
#include "color_space.glsl"

// The end of the run: a cup with a mosaic, amber gems and gilded runes that turn green on completion.
AltarDesign goalDesign() {
    AltarDesign design;
    design.artwork = goalArtwork;
    design.sandstone = 0.88;
    design.arrowGap = 1.25;
    design.channelRadius = goalChannelRadius;
    design.channelHalfWidth = goalChannelHalfWidth;
    design.gemCount = 72;
    design.gemDark = linearRgb(goalGemDark);
    design.gemBright = linearRgb(goalGemBright);
    design.runeRadius = goalRuneRadius;
    design.runeHalfHeight = goalRuneHalfHeight;
    return design;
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

// Quiet gilded waiting inlay, a dramatic gold wave, then softly breathing emerald runes.
AltarLight goalLight(AltarData altar, int slot) {
    bool complete = altar.capture >= (altarCaptureHolding + altarCaptureComplete) * 0.5;
    // Symmetrical exponential cusp (~3.6 s period): long steady glow, brief bright bloom peak, smooth return.
    float breath = complete ? exp(-11.0 * abs(fract(scene.seconds / 3.6) - 0.5)) : 0.0;
    RuneWave wave = runeWave(altar.progress, slot);
    vec3 waiting = linearRgb(waitingGoalRuneColor);
    AltarLight light;
    light.pulseTint = altar.tint;
    light.gemTint = linearRgb(goalGemGlow);
    light.gemGlow = complete ? mix(0.85, 2.10, breath) : clamp(altar.capture, altarCaptureIdle, altarCaptureHolding);
    if (complete) {
        light.runeTint = altar.tint;
        light.runeGlow = max(0.08, mix(0.90, 2.25, breath) + 1.15 * altar.pulse);
        light.runeFlare = max(altar.pulse, 0.0) + 0.48 * breath;
    } else {
        light.runeTint = mix(waiting, altar.tint, wave.lit);
        light.runeGlow = max(0.08, mix(0.08, steadyGlow, wave.lit) + wave.surge);
        light.runeFlare = wave.surge / 1.88;
    }
    light.runeWhiteness = 0.0;
    light.runeStain = waiting * 0.65;
    light.runeStained = 0.26;
    return light;
}

#endif
