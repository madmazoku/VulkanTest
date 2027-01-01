#ifndef VULKANTEST_BOARD_INPUTS_GLSL
#define VULKANTEST_BOARD_INPUTS_GLSL

// What board.vert passes to every fragment shader of the main pass.
layout(location = 0) in vec3 localPosition;
layout(location = 1) in vec3 localDirection;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in float vertexOpacity;
layout(location = 5) in vec2 materialPoint;
layout(location = 6) noperspective in vec2 triangleCoord;
layout(location = 0) out vec4 pixel;

#endif
