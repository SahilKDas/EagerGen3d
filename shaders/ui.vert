#version 450

layout(location = 0) in vec2 position;

layout(push_constant) uniform UiPush {
    vec4 screenAndPointSize;
    vec4 color;
} pushData;

void main() {
    vec2 normalized = position / pushData.screenAndPointSize.xy;
    gl_Position = vec4(normalized * 2.0 - 1.0, 0.0, 1.0);
    gl_PointSize = pushData.screenAndPointSize.z;
}
