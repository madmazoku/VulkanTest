// Layers of the garden texture array, baked by tools/bake_turf.py and sampled by the board shaders.
// Included by shader_interface.h, so C++ and GLSL share them.
// The baker reads the same lines, so keep one `SHARED_CONST int name = number;` per line.

SHARED_CONST int lawnLayer = 0;
SHARED_CONST int bladeTipLayer = 1;
SHARED_CONST int cloverLayer = 2; // 4 x 4 plants.
SHARED_CONST int cloverBendLayer = 3;
SHARED_CONST int flowerLayer = 4;     // Two layers of 2 x 2 flowers.
SHARED_CONST int flowerBendLayer = 6; // Bends of both flower layers.
SHARED_CONST int gravelLayer = 7;
SHARED_CONST int gravelReliefLayer = 8;
SHARED_CONST int gravelPlacementLayer = 9; // Never filtered.
SHARED_CONST int fieldstoneLayer = 10;
SHARED_CONST int stoneGrainLayer = 11;
SHARED_CONST int crushedStoneLayer = 12;
SHARED_CONST int altarStoneLayer = 13;   // Three layers: start, goal and checkpoint.
SHARED_CONST int altarOutlineLayer = 16; // One color channel per design.
SHARED_CONST int altarHeightLayer = 17;  // One color channel per design.
SHARED_CONST int runeLayer = 18;
SHARED_CONST int gardenLayerCount = 19;
