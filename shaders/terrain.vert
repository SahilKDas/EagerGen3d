#version 450

layout(location = 0) in uvec2 inPositionXY;
layout(location = 1) in uint inPositionZ;
layout(location = 2) in uint inMaterial;
layout(location = 3) in ivec3 inNormal;

layout(push_constant) uniform TerrainPush {
    mat4 viewProjection;
    vec4 originAndFog;
    vec4 cameraAndTime;
    vec4 weather;
} pushData;

layout(location = 0) out vec3 color;
layout(location = 1) out vec3 normal;
layout(location = 2) out float ambient;
layout(location = 3) out float distanceToCamera;
layout(location = 4) out vec3 worldPosition;
layout(location = 5) flat out uint material;

void main() {
    const float fixedPointScale = 1.0 / 16.0;
    worldPosition = vec3(float(inPositionXY.x) * fixedPointScale + pushData.originAndFog.x,
                         float(inPositionXY.y) * fixedPointScale,
                         float(inPositionZ) * fixedPointScale + pushData.originAndFog.y);
    material = inMaterial;
    normal = vec3(inNormal) * (1.0 / 127.0);
    if (material == 4u && worldPosition.y > 52.5) {
        float windIntensity = pushData.weather.w;
        float time = pushData.cameraAndTime.w;
        float waveScale = 1.0 + windIntensity * 1.8;
        worldPosition.y += sin(worldPosition.x * 0.31 + time * (0.85 + windIntensity)) * 0.035 * waveScale;
        worldPosition.y += sin(worldPosition.z * 0.23 - time * 0.62) * 0.025 * waveScale;
    }

    float heightFactor = clamp(worldPosition.y / 72.0, 0.0, 1.0);
    float variation = fract(sin(dot(worldPosition.xz, vec2(12.9898, 78.233))) * 43758.5453);
    if (material == 1u) {
        color = normal.y > 0.5 ? mix(vec3(0.17, 0.46, 0.10), vec3(0.30, 0.67, 0.17), variation)
                               : vec3(0.30, 0.35, 0.12);
    } else if (material == 2u) {
        color = mix(vec3(0.34, 0.22, 0.11), vec3(0.48, 0.32, 0.16), variation);
    } else if (material == 3u) {
        color = mix(vec3(0.20, 0.21, 0.23), vec3(0.48, 0.49, 0.50), heightFactor);
    } else if (material == 4u) {
        color = mix(vec3(0.035, 0.22, 0.37), vec3(0.08, 0.42, 0.62), variation);
    } else if (material == 5u) {
        vec3 sandColor = mix(vec3(0.68, 0.55, 0.30), vec3(0.88, 0.75, 0.45), variation);
        vec3 cliffColor = mix(vec3(0.23, 0.22, 0.20), vec3(0.43, 0.38, 0.29), heightFactor);
        color = mix(cliffColor, sandColor, smoothstep(0.36, 0.72, normal.y));
    } else if (material == 6u) {
        vec3 snowColor = mix(vec3(0.69, 0.78, 0.82), vec3(0.94, 0.97, 0.98), normal.y * 0.5 + 0.5);
        vec3 snowCliff = mix(vec3(0.29, 0.31, 0.33), vec3(0.55, 0.57, 0.58), heightFactor);
        color = mix(snowCliff, snowColor, smoothstep(0.32, 0.68, normal.y));
    } else if (material == 7u) {
        color = normal.y > 0.5 ? vec3(0.44, 0.29, 0.12) : vec3(0.31, 0.18, 0.07);
    } else if (material == 8u) {
        color = mix(vec3(0.07, 0.28, 0.06), vec3(0.18, 0.48, 0.10), variation);
    } else if (material == 9u) {
        color = mix(vec3(0.33, 0.34, 0.35), vec3(0.51, 0.47, 0.39), variation);
    } else if (material == 11u) {
        color = mix(vec3(0.35, 0.34, 0.30), vec3(0.60, 0.58, 0.50), variation);
    } else if (material == 12u) {
        color = mix(vec3(0.035, 0.16, 0.08), vec3(0.13, 0.38, 0.18), variation);
    } else if (material == 13u) {
        color = mix(vec3(0.18, 0.22, 0.52), vec3(0.42, 0.68, 0.90), variation);
    } else if (material == 14u) {
        color = mix(vec3(0.055, 0.045, 0.052), vec3(0.19, 0.11, 0.10), variation);
    } else if (material == 15u) {
        vec3 grassColor = mix(vec3(0.17, 0.46, 0.10), vec3(0.30, 0.67, 0.17), variation);
        vec3 rockColor = mix(vec3(0.25, 0.26, 0.27), vec3(0.48, 0.49, 0.50), heightFactor);
        vec3 sandColor = mix(vec3(0.68, 0.55, 0.30), vec3(0.88, 0.75, 0.45), variation);
        vec3 snowColor = mix(vec3(0.75, 0.82, 0.85), vec3(0.95, 0.98, 1.0), variation);
        float rockWeight = 1.0 - smoothstep(0.42, 0.76, normal.y);
        float beachWeight = 1.0 - smoothstep(53.0, 58.0, worldPosition.y);
        float snowWeight = smoothstep(137.0, 151.0, worldPosition.y) *
                           smoothstep(0.34, 0.72, normal.y);
        color = mix(grassColor, rockColor, rockWeight);
        color = mix(color, sandColor, beachWeight);
        color = mix(color, snowColor, snowWeight);
    } else {
        color = mix(vec3(0.08, 0.35, 0.12), vec3(0.15, 0.53, 0.20), variation);
    }

    ambient = normal.y > 0.5 ? 1.0 : (normal.y < -0.5 ? 0.59 : 0.80);
    vec4 clipPosition = pushData.viewProjection * vec4(worldPosition, 1.0);
    gl_Position = clipPosition;
    distanceToCamera = clipPosition.w;
}
