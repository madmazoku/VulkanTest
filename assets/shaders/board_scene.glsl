// Matches Scene and Push in board_renderer.cpp. Material and marker colors are linear.
layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 lightDirection; // World-space direction towards the light.
    vec4 eye;
    vec4 boardSize; // Board extent XY, standard ball radius, lava elevation.
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, blend half-width.
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint, w selects plain (0), smooth (1) or rough (2) floor.
    vec4 markers[4];
    vec4 markerPaint[4]; // Tint RGB and start/goal highlight or checkpoint visit flag.
    vec2 cup; // Material radius and rolling resistance.
    float checkpointRadiusFactor;
    float wireframe;
    vec4 lava;
    vec4 skyOffset; // Displacement XY, framebuffer size ZW.
    vec4 skyMotion; // Galaxy spin XY, cloud drift, meteor intensity.
    vec4 meteor; // Head XY, unit travel direction ZW.
    vec4 sight; // Inverse XY extent, wall half-width, distance limit.
    vec4 shadow; // World units per texel, receiver slope scale, linear filtering, reserved.
    vec3 roomUp;
    float skyBrightness;
    vec4 ball; // Board-space center and radius.
    vec4 contact; // Inverse map span, wall height, throat scale, light reach in pit radii.
    mat4 worldToBoard;
    vec4 ballPaint;  // Linear albedo and panel flag.
    vec4 ballFinish; // Roughness, metallic, directional map width and slice height.
    mat4 boardToBall; // Inverse of the rotation applied to the football panels.
    vec4 masonry; // Half frame width and inner corner radius, in board units.
    vec4 trailParams; // Point count and inverse footprint radius.
    vec4 trailBounds[4]; // Board XY bounds for each group of eight segments.
    vec4 trailPoints[32]; // Contact XY, age in recovery periods, reciprocal squared segment length.
    uvec4 altarRunes[2]; // Two 30-bit words per site (sites 0..3): 6 glyphs x 5 bits each.
    vec4 altarCapture; // Grounded capture-zone state for sites 0..3 (2.0 = goal complete).
    vec4 altarPulse;   // Brief surge-dip-lock completion pulse for sites 0..3.
} scene;

// options.x: 0 beacon, 1 lit surface, 2 football, 3 floor, 4 additive lava light, 5 sky.
layout(push_constant) uniform Draw {
    mat4 model;
    vec4 color;
    vec4 options;
} draw;
