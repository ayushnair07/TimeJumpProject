#version 330 core
in vec2 vUV;
in vec3 vNormal;
in vec3 vWorldPos;
in vec4 vFragPosLightSpace;
out vec4 FragColor;

uniform sampler2D uTex;
uniform sampler2D uShadowMap;
uniform vec3 lightPos;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 viewPos;
uniform float uShadowStrength;

float ShadowCalculation(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }

    float bias = max(0.004 * (1.0 - dot(normal, lightDir)), 0.0015);
    float currentDepth = projCoords.z;
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    return (shadow / 9.0) * uShadowStrength;
}

void main() {
    vec4 tex = texture(uTex, vUV);
    if (tex.a < 0.5) discard;

    vec3 N = normalize(vNormal);
    vec3 L = normalize(lightPos - vWorldPos);
    float shadow = ShadowCalculation(vFragPosLightSpace, N, L);

    vec3 ambient = ambientColor * tex.rgb;
    vec3 diffuse = max(dot(N, L), 0.0) * lightColor * tex.rgb * (1.0 - shadow);
    FragColor = vec4(ambient + diffuse, 1.0);
}
