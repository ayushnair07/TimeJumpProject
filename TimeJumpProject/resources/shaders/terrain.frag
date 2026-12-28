#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
in vec4 FragPosLightSpace;

out vec4 FragColor;

uniform sampler2D uTex;
uniform sampler2D uShadowMap;
uniform vec3 lightPos;
uniform vec3 viewPos;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform float uSpecularStrength;
uniform float uShininess;
uniform float uShadowStrength;

struct SpotLight {
    vec3 position;
    vec3 direction;
    float cutOff;
    float outerCutOff;
    vec3 color;
    float intensity;
    float constant;
    float linear;
    float quadratic;
    bool enabled;
};
uniform SpotLight spot;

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

vec3 CalcSpotLight(SpotLight s, vec3 normal, vec3 fragPos, vec3 viewDir, vec3 albedo) {
    if (!s.enabled) return vec3(0.0);

    vec3 lightDir = normalize(s.position - fragPos);
    float distance = length(s.position - fragPos);
    float attenuation = 1.0 / (s.constant + s.linear * distance + s.quadratic * distance * distance);

    float theta = dot(lightDir, normalize(-s.direction));
    float epsilon = s.cutOff - s.outerCutOff;
    float spotFactor = clamp((theta - s.outerCutOff) / max(epsilon, 0.0001), 0.0, 1.0);

    float diff = max(dot(normal, lightDir), 0.0);
    vec3 halfVec = normalize(lightDir + viewDir);
    float spec = pow(max(dot(normal, halfVec), 0.0), uShininess);
    return (diff * s.color * albedo + spec * s.color * uSpecularStrength)
         * s.intensity * spotFactor * attenuation;
}

void main() {
    vec3 albedo = texture(uTex, TexCoord).rgb;
    vec3 N = normalize(Normal);
    vec3 L = normalize(lightPos - FragPos);
    vec3 V = normalize(viewPos - FragPos);

    vec3 ambient = ambientColor * albedo;
    vec3 diffuse = max(dot(N, L), 0.0) * lightColor * albedo;
    float spec = pow(max(dot(N, normalize(L + V)), 0.0), uShininess);
    vec3 specular = lightColor * (spec * uSpecularStrength);

    float shadow = ShadowCalculation(FragPosLightSpace, N, L);
    vec3 color = ambient + (diffuse + specular) * (1.0 - shadow)
               + CalcSpotLight(spot, N, FragPos, V, albedo);
    FragColor = vec4(color, 1.0);
}
