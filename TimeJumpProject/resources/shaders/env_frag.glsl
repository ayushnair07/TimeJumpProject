#version 330 core
out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;

uniform vec3 viewPos;
uniform samplerCube skybox;
uniform float uDayFactor;
uniform vec3 baseColor;
uniform float metal;
uniform float roughness;

void main()
{
    vec3 N = normalize(Normal);
    vec3 V = normalize(viewPos - FragPos);
    vec3 R = reflect(-V, N);
    R.y = -R.y; // cube capture is flipped on Y

    vec3 reflectionColor = texture(skybox, R).rgb;
    float day = clamp(uDayFactor, 0.0, 1.0);
    vec3 finalReflection = mix(vec3(0.05, 0.07, 0.12), reflectionColor, pow(day, 0.35));

    vec3 finalColor = mix(baseColor, finalReflection, metal);
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 2.0);
    finalColor = mix(finalColor, finalReflection, fresnel * (1.0 - roughness * 0.5));

    finalColor = finalColor / (finalColor + vec3(1.0));
    finalColor = pow(finalColor, vec3(1.0 / 2.2));
    FragColor = vec4(finalColor, 1.0);
}
