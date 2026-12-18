#version 450

layout(location = 0) in vec4 field;
layout(location = 0) out vec4 contact;

void main() {
    contact = field;
}
