#version 450

layout(push_constant) uniform UiPush {
    vec4 screenAndPointSize;
    vec4 color;
} pushData;

layout(location = 0) out vec4 fragmentColor;

void main() {
    fragmentColor = pushData.color;
}
