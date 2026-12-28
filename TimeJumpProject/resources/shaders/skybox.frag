#version 330 core
in vec3 TexCoords;
out vec4 FragColor;

uniform samplerCube skybox;
uniform float uDayFactor; // 0 night .. 1 day
uniform sampler2D uStars;

void main() {
    vec3 dayColor = texture(skybox, TexCoords).rgb;
    float day = clamp(uDayFactor, 0.0, 1.0);
    float night = 1.0 - day;

    vec3 nightTint = vec3(0.01, 0.02, 0.05);
    vec3 mixed = mix(nightTint, dayColor, pow(day, 0.5));

    vec3 starColor = vec3(0.0);
    if (night > 0.05) {
        float u = 0.5 + atan(TexCoords.z, TexCoords.x) / (2.0 * 3.14159265);
        float v = 0.5 - asin(clamp(TexCoords.y, -1.0, 1.0)) / 3.14159265;
        starColor = texture(uStars, vec2(u, v)).rgb * night * 1.5;
    }

    vec3 outc = pow(mixed + starColor, vec3(1.0 / 2.2));
    FragColor = vec4(outc, 1.0);
}
