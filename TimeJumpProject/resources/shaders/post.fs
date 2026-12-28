#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform float uJump; // 0 = normal, 1 = fully jumped
uniform float uTime;

const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);

float rand(vec2 co) {
    return fract(sin(dot(co.xy, vec2(12.9898, 78.233))) * 43758.5453);
}

vec3 desat(vec3 c, float amount) {
    float l = dot(c, LUMA);
    return mix(c, vec3(l), amount);
}

void main() {
    // strongest FX in the middle of the jump
    float pulse = clamp(1.0 - abs(uJump - 0.5) * 2.0, 0.0, 1.0);
    float fx = max(uJump * 0.55, pulse);

    vec2 center = vec2(0.5);
    vec2 dir = vUV - center;
    float dist = length(dir);

    float warp = pulse * 0.08 * dist;
    vec2 warped = center + dir * (1.0 - warp);

    float ca = pulse * 0.012 + uJump * 0.004;
    vec2 caDir = (dist > 1e-4) ? normalize(dir) : vec2(0.0);
    float r = texture(uScene, warped + caDir * ca).r;
    float g = texture(uScene, warped).g;
    float b = texture(uScene, warped - caDir * ca).b;
    vec3 color = vec3(r, g, b);

    if (pulse > 0.05) {
        vec3 blurAcc = color;
        float wsum = 1.0;
        for (int i = 1; i <= 4; ++i) {
            float t = float(i) / 4.0;
            vec2 off = caDir * (pulse * 0.035 * t);
            blurAcc += texture(uScene, warped + off).rgb;
            blurAcc += texture(uScene, warped - off).rgb;
            wsum += 2.0;
        }
        color = mix(color, blurAcc / wsum, pulse * 0.85);
    }

    color = desat(color, mix(0.0, 0.55, uJump));
    color = mix(color, color * vec3(1.05, 0.92, 0.72), uJump * 0.45);

    float flash = smoothstep(0.35, 0.5, uJump) * smoothstep(0.65, 0.5, uJump);
    color = mix(color, vec3(1.0), flash * 0.85);

    float vign = smoothstep(0.95, 0.35, dist);
    color *= mix(1.0, vign, fx * 0.85);
    color *= mix(1.0, 0.72, uJump * 0.5);

    float gN = rand(vUV * (uTime * 12.0 + 3.0));
    color += (gN * 2.0 - 1.0) * (0.045 * fx);
    color = pow(color, vec3(mix(1.0, 0.92, pulse)));

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
