#ifndef VULKANTEST_ALTAR_CHECKPOINT_GLSL
#define VULKANTEST_ALTAR_CHECKPOINT_GLSL

#include "altar_parts.glsl"
#include "color_space.glsl"

// A place to respawn: amethyst gems and runes that are dark at first, violet once visited
// and icy blue while the ball respawns here.
AltarDesign checkpointDesign() {
    AltarDesign design;
    design.artwork = checkpointArtwork;
    design.sandstone = 0.28;
    design.arrowGap = 1.155;
    design.channelRadius = checkpointChannelRadius;
    design.channelHalfWidth = checkpointChannelHalfWidth;
    design.gemCount = 48;
    design.gemDark = linearRgb(checkpointGemDark);
    design.gemBright = linearRgb(checkpointGemBright);
    design.runeRadius = checkpointRuneRadius;
    design.runeHalfHeight = checkpointRuneHalfHeight;
    return design;
}

AltarLight checkpointLight(AltarData altar, int slot) {
    bool visited = altar.highlight > 0.0;
    RuneWave wave = runeWave(altar.progress, slot);
    vec3 activeBlue = linearRgb(activeCheckpointColor);
    vec3 dimViolet = linearRgb(visitedRuneColor);
    float dimGlow = visited ? 0.30 : 0.0;
    float activePulse = altar.progress >= 1.0 ? 1.15 * altar.pulse : 0.0;
    AltarLight light;
    light.pulseTint = activeBlue;
    light.gemTint = linearRgb(checkpointGemGlow);
    light.gemGlow = clamp(altar.capture, altarCaptureIdle, altarCaptureHolding);
    light.runeTint = visited ? mix(dimViolet, activeBlue, wave.lit) : activeBlue;
    light.runeGlow = max(dimGlow, mix(dimGlow, steadyGlow, wave.lit) + wave.surge + activePulse);
    light.runeFlare = wave.surge / 1.88 + max(activePulse, 0.0);
    light.runeWhiteness = 0.0;
    light.runeStain = dimViolet * 0.95;
    light.runeStained = visited ? 0.62 * (1.0 - wave.lit) : 0.0;
    return light;
}

#endif
