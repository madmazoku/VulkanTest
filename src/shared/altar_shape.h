// Sizes of the altars, in pad radii. Included by shader_interface.h, so C++ and GLSL share them.
// tools/bake_turf.py reads the same lines, so keep one `SHARED_CONST float name = number;` per line.

// Channels of the shared, base-level altar outline.
SHARED_CONST int startArtwork = 0;
SHARED_CONST int goalArtwork = 1;
SHARED_CONST int checkpointArtwork = 2;

// Outer edge of the round stone slab. The four arrows lie outside it.
SHARED_CONST float startRimRadius = 1.115f;
SHARED_CONST float goalRimRadius = 1.205f; // Wider than on the other altars.
SHARED_CONST float checkpointRimRadius = 1.105f;

// Inner mesh radius, with clearance around the complete silhouette and all four arrows.
// The arrows are drawn in tools/bake_turf.py, and its test checks that they fit.
SHARED_CONST float startArrowReach = 1.84f;
SHARED_CONST float goalArrowReach = 1.73f; // These arrows face inward and have shorter tails.
SHARED_CONST float checkpointArrowReach = 1.84f;

// Outer arrow tips and maximum head half-widths, shared with the texture baker.
SHARED_CONST float startArrowTip = 1.800f;
SHARED_CONST float goalArrowTip = 1.693f;
SHARED_CONST float checkpointArrowTip = 1.805f;
SHARED_CONST float startArrowHalfWidth = 0.222f;
SHARED_CONST float goalArrowHalfWidth = 0.169f;
SHARED_CONST float checkpointArrowHalfWidth = 0.152f;

// Jewelled channels. The simulation brakes and captures the ball at the lines of the goal and checkpoints.
SHARED_CONST float startChannelRadius = 0.555f;
SHARED_CONST float goalChannelRadius = 0.800f;
SHARED_CONST float checkpointChannelRadius = 0.560f;
SHARED_CONST float startChannelHalfWidth = 0.026f;
SHARED_CONST float goalChannelHalfWidth = 0.025f;
SHARED_CONST float checkpointChannelHalfWidth = 0.024f;

// The part of the goal where the ball must settle.
SHARED_CONST float goalSettleRadius = 0.28f;

// Rings of runes. Equal glyph height of 0.164 metres across pad radii 0.61, 0.88 and 0.77.
SHARED_CONST float startRuneRadius = 0.848f;
SHARED_CONST float goalRuneRadius = 1.015f;
SHARED_CONST float checkpointRuneRadius = 0.845f;
SHARED_CONST float startRuneHalfHeight = 0.1344f;
SHARED_CONST float goalRuneHalfHeight = 0.0932f;
SHARED_CONST float checkpointRuneHalfHeight = 0.1065f;

// Encoding of the baked textures.
SHARED_CONST float altarSpan = 4.5f;          // Width of a texture layer.
SHARED_CONST float altarEdgeScale = 300.0f;   // Byte steps per radius in the distance to the outline.
SHARED_CONST float altarReliefDepth = 0.073f; // Height of the full byte range.
SHARED_CONST float runeHaloReach = 0.42f;     // Reach of the glyph distance field, in glyph half-heights.
SHARED_CONST float runeAtlasScale = 31.0f;    // Texels per glyph half-height in a 64 x 128 cell.
