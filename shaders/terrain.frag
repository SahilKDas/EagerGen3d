#version 450

layout(location = 0) in vec3 color;
layout(location = 1) in vec3 normalInput;
layout(location = 2) in float ambient;
layout(location = 3) in float distanceToCamera;
layout(location = 4) in vec3 worldPosition;
layout(location = 5) flat in uint material;

layout(push_constant) uniform TerrainPush {
    mat4 viewProjection;
    vec4 originAndFog;
    vec4 cameraAndTime;
    vec4 weather;
} pushData;

layout(location = 0) out vec4 fragmentColor;

void main() {
    vec3 sunDirection = normalize(vec3(0.45, 0.82, 0.34));
    vec3 surfaceNormal = normalize(normalInput);
    vec3 viewDirection = normalize(pushData.cameraAndTime.xyz - worldPosition);
    float diffuse = 0.46 + 0.54 * max(dot(surfaceNormal, sunDirection), 0.0);
    float weatherLight = (1.0 - pushData.weather.y * 0.62) + pushData.weather.z * 0.85;
    vec3 lit = color * diffuse * ambient * weatherLight;
    float alpha = 1.0;
    if (material == 4u) {
        float time = pushData.cameraAndTime.w;
        float shimmer = sin(worldPosition.x * 0.45 + worldPosition.z * 0.37 + time * 1.5) * 0.035;
        float specular = pow(max(dot(reflect(-sunDirection, surfaceNormal), viewDirection), 0.0), 48.0);
        float fresnel = pow(1.0 - max(dot(viewDirection, surfaceNormal), 0.0), 3.0);
        lit = (color * (0.72 + shimmer) + vec3(0.68, 0.86, 0.94) * specular * 0.75) * weatherLight;
        lit = mix(lit, vec3(0.18, 0.52, 0.72), fresnel * 0.35);
        alpha = mix(0.62, 0.78, fresnel);
    } else if (material == 6u) {
        float snowGlint = pow(max(dot(reflect(-sunDirection, surfaceNormal), viewDirection), 0.0), 24.0);
        lit += vec3(0.22, 0.25, 0.28) * snowGlint;
    } else if (material == 13u) {
        float crystalGlint = pow(max(dot(reflect(-sunDirection, surfaceNormal), viewDirection), 0.0), 18.0);
        lit += vec3(0.16, 0.28, 0.55) * (0.18 + crystalGlint * 0.9);
    }

    float fogIntensity = pushData.weather.x;
    float darkness = pushData.weather.y;
    float lightning = pushData.weather.z;
    vec3 clearFog = vec3(0.49, 0.68, 0.84);
    vec3 stormFog = vec3(0.22, 0.27, 0.32) + vec3(lightning * 0.42);
    vec3 fogColor = mix(clearFog, stormFog, clamp(darkness + fogIntensity * 0.35, 0.0, 1.0));
    float fogStart = mix(pushData.originAndFog.z, 18.0, fogIntensity);
    float fogEnd = mix(pushData.originAndFog.w, 72.0, fogIntensity);
    float fog = smoothstep(fogStart, fogEnd, max(distanceToCamera, 0.0));
    fragmentColor = vec4(mix(lit, fogColor, fog), mix(alpha, 1.0, fog));
}
