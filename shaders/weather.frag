#version 450

layout(location = 0) in float alpha;

layout(push_constant) uniform WeatherPush {
    mat4 viewProjection;
    vec4 configuration;
} pushData;

layout(location = 0) out vec4 fragmentColor;

void main() {
    if (pushData.configuration.y > 0.5) {
        vec2 point = gl_PointCoord * 2.0 - 1.0;
        float radius = length(point);
        if (radius > 1.0) discard;
        fragmentColor = vec4(0.92, 0.96, 1.0,
                             alpha * (1.0 - smoothstep(0.65, 1.0, radius)));
    } else {
        fragmentColor = vec4(0.55, 0.74, 0.92, alpha);
    }
}
