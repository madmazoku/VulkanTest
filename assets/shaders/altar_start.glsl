#ifndef VULKANTEST_ALTAR_START_GLSL
#define VULKANTEST_ALTAR_START_GLSL

#include "altar_parts.glsl"
#include "color_space.glsl"

// The place where the run begins: sapphire gems and runes that shine while the ball respawns here.
AltarDesign startDesign() {
    AltarDesign design;
    design.artwork = startArtwork;
    design.sandstone = 0.30;
    design.arrowGap = 1.155;
    design.channelRadius = startChannelRadius;
    design.channelHalfWidth = startChannelHalfWidth;
    design.gemCount = 48;
    design.gemDark = linearRgb(startGemDark);
    design.gemBright = linearRgb(startGemBright);
    design.runeRadius = startRuneRadius;
    design.runeHalfHeight = startRuneHalfHeight;
    return design;
}

AltarLight startLight(AltarData altar) {
    bool respawns = altar.highlight > 0.0;
    AltarLight light;
    light.pulseTint = altar.tint;
    light.gemTint = vec3(0.0);
    light.gemGlow = 0.0;
    light.runeTint = altar.tint;
    // Keep a bright ice-white spine inside a crisp sapphire halo so it reads as light without washing the stone.
    light.runeGlow = respawns ? 1.38 : 0.0;
    light.runeFlare = 0.0;
    light.runeWhiteness = respawns ? 0.34 : 0.0;
    light.runeStain = altar.tint * 0.45;
    light.runeStained = respawns ? 0.0 : 0.40;
    return light;
}

#endif
