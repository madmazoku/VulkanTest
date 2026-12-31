// Layers of the garden texture array, baked by tools/bake_turf.py and sampled by the board shaders.
// Included by shader_interface.h, so C++ and GLSL share them.
// The baker reads the same lines, so keep one `SHARED_CONST type name = number;` per line.
// Signed bytes are centered at 128 unless noted otherwise.

SHARED_CONST int lawnLayer = 0;       // R: blade value, G: patch warmth, BA: XY slopes (centered at 127.5).
SHARED_CONST int bladeTipLayer = 1;   // RG: tilt XY (/127), B: tone, A: coverage.
SHARED_CONST int cloverLayer = 2;     // 4 x 4 plants. RGB: premultiplied albedo, A: coverage.
SHARED_CONST int cloverBendLayer = 3; // RG: bend vector XY (centered at 128).
SHARED_CONST int flowerLayer = 4;     // Two layers of 2 x 2 flowers. RGB: premultiplied albedo, A: coverage.
SHARED_CONST int flowerBendLayer = 6; // RG: page 0 bend XY, BA: page 1 bend XY (centered at 128).
SHARED_CONST int gravelLayer = 7;     // RGB: pebble/soil albedo, A: glass mask.
SHARED_CONST int gravelReliefLayer = 8;    // RG: slopes (128), B: cover, A: soil tone (128*t).
SHARED_CONST int gravelPlacementLayer = 9; // Unfiltered. RG: 4*delta, BA: soil slope (128).
SHARED_CONST int fieldstoneLayer = 10;     // R: edge distance, GB: inward normal XY (/127), A: stone tint.
SHARED_CONST int stoneGrainLayer = 11;     // RG: variation, B: grit, A: flecks (centered at 128).
SHARED_CONST int crushedStoneLayer = 12;   // R: soil/chip tone, G: chip coverage, BA: XY slopes.
SHARED_CONST int altarStoneLayer = 13;     // Start/goal/checkpoint. R: tone, G: inlay, BA: XY slopes (/104).
SHARED_CONST int altarOutlineLayer = 16;   // RGB: signed distance per altar design (altarEdgeScale).
SHARED_CONST int altarHeightLayer = 17;    // RGB: relief height / altarReliefDepth per altar design.
SHARED_CONST int runeLayer = 18;           // R: SDF, G: chisel depth, BA: XY slopes (centered at 128).
// Two halves of the ball, R: progress of gilding, G: engraving, B: tone of the wood, A: patina. Then a layer
// for both, RG and BA: progress of melting, veins and scales.
SHARED_CONST int ballLayer = 19;
SHARED_CONST int gardenLayerCount = 22;
SHARED_CONST float ballMapSpan = 3.2f; // Width of a ball layer, in ball radii.
