#version 450

layout(location = 0) in vec3 position;

layout(push_constant) uniform Shadow {
    mat4 lightMvp;
} shadow;

void main() {
    gl_Position = shadow.lightMvp * vec4(position, 1.0);
}
