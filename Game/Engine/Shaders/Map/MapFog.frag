#version 150 core
out vec4 fragmentColor;

uniform vec2 screenSize;
uniform vec2 viewPos;
uniform vec2 viewSinCos;
uniform vec2 pixelSize;
uniform vec2 regionOrigin;
uniform vec2 regionSize;
uniform vec4 fogColour;
uniform float density;
uniform float noiseScale;
uniform vec2 velocity;
uniform float turbulence;
uniform float seed;
uniform float time;
uniform float lit;
uniform sampler2D ambientLight;
uniform sampler2D directLight;
uniform sampler2D fogNoise;

vec2 sampleNoise(vec2 p, vec2 seedOffset) {
    return texture(fogNoise, p * 0.0625 + seedOffset).rg;
}

vec2 field2(vec2 p, vec2 seedOffset) {
    vec2 result = sampleNoise(p, seedOffset) * 0.65;
    p = mat2(1.6, 1.2, -1.2, 1.6) * p + vec2(23.7, 15.3);
    result += sampleNoise(p, seedOffset) * 0.35;
    return result;
}

float field1(vec2 p, vec2 seedOffset) {
    float result = sampleNoise(p, seedOffset).r * 0.55;
    p = mat2(1.6, 1.2, -1.2, 1.6) * p + vec2(23.7, 15.3);
    result += sampleNoise(p, seedOffset).g * 0.30;
    p = mat2(1.6, 1.2, -1.2, 1.6) * p + vec2(11.3, 19.1);
    result += sampleNoise(p, seedOffset).r * 0.15;
    return result;
}

void main() {
    vec2 uv = gl_FragCoord.xy / pixelSize;
    vec2 offset = (vec2(uv.x, 1.0 - uv.y) - 0.5) * screenSize;
    vec2 world = viewPos + screenSize * 0.5 + vec2(
        offset.x * viewSinCos.y - offset.y * viewSinCos.x,
        offset.x * viewSinCos.x + offset.y * viewSinCos.y);
    vec2 local = world - regionOrigin;
    if (local.x < 0.0 || local.y < 0.0 || local.x >= regionSize.x || local.y >= regionSize.y)
        discard;
    vec2 p = (world - velocity * time) / noiseScale;
    vec2 seedOffset = fract(vec2(seed * 0.137, seed * 0.293));
    vec2 warp = field2(p + vec2(3.7, 9.2), seedOffset);
    float value = field1(p + (warp - 0.5) * turbulence * 3.0, seedOffset);
    float coverage = smoothstep(0.25, 0.75, value);
    float alpha = (1.0 - exp(-2.0 * density * coverage)) * fogColour.a;
    vec3 light = mix(vec3(1.0), clamp(texture(ambientLight, uv).rgb + texture(directLight, uv).rgb, 0.0, 1.0), lit);
    fragmentColor = vec4(fogColour.rgb * light, alpha);
}
