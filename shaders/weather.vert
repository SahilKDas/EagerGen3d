#version 450

layout(location = 0) in vec4 positionAndAlpha;

layout(push_constant) uniform WeatherPush {
    mat4 viewProjection;
    vec4 configuration;
} pushData;

layout(location = 0) out float alpha;

void main() {
    gl_Position = pushData.viewProjection * vec4(positionAndAlpha.xyz, 1.0);
    gl_PointSize = pushData.configuration.x;
    alpha = positionAndAlpha.w;
}
