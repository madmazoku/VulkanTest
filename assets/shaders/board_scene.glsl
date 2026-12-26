#include "../../src/shared/shader_interface.h"

layout(set = 0, binding = 0) uniform SceneBlock { SceneData scene; };
layout(push_constant) uniform DrawBlock { DrawData draw; };
