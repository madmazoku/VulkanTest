#include "../../src/shared/shader_interface.h"

layout(set = 0, binding = sceneBinding) uniform SceneBlock { SceneData scene; };
layout(push_constant) uniform DrawBlock { DrawData draw; };
