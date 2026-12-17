#define LUDORK_RIBBON
uniform float uSoftness, uRepeat;
uniform vec4 uRect;

vec2 ribbonUv(vec2 uv) {
    float along = uRepeat > 0.5 ? fract(uv.x) : uv.x;
    return uRect.xy + vec2(along,uv.y) * uRect.zw;
}

float ribbonMask(float v) {
    return uSoftness > 0.0 ? smoothstep(0.0, uSoftness, 1.0 - abs(v * 2.0 - 1.0)) : 1.0;
}
