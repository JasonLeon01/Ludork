#version 150 core
in vec4 vUv;
in float vFrameMix;
in vec4 vLocal;
in vec4 vAxes;
in float vWeight;
uniform sampler2D uImage;
uniform vec2 uStrength;
uniform vec3 uDistortion;
out vec4 field;
// LUDORK_NOISE

vec2 sampleVector(vec2 uv) {
    vec4 sampleValue = texture(uImage, uv);
    return clamp((sampleValue.rg * 255.0 - 128.0) / 127.0, -1.0, 1.0) * sampleValue.a;
}

vec2 displacement() {
    float mode = uDistortion.x;
    if (mode == LUDORK_TEXTURE) {
        vec2 offset = sampleVector(vUv.xy);
        if (vFrameMix > 0.0) offset = mix(offset, sampleVector(vUv.zw), vFrameMix);
        return offset;
    }
    vec2 pos = vLocal.xy;
    float r = length(pos);
    if (mode == LUDORK_RADIAL) {
        float ring = smoothstep(0.35, 0.68, r) * (1.0 - smoothstep(0.68, 1.0, r));
        return pos * (ring / max(r, 0.0001));
    }
    float mask = 1.0 - smoothstep(0.25, 1.0, r);
    if (mode == LUDORK_NOISE_MODE) {
        vec2 p = pos * uDistortion.y + vec2(0.8, 0.6) * (vLocal.z * uDistortion.z);
        return noiseField(p, floor(vLocal.w * 65536.0), false) * mask;
    }
    return vec2(mask, 0.0);
}

void main() {
    vec2 offset = mat2(vAxes.xy, vAxes.zw) * (displacement() * uStrength * vWeight);
    field = max(vec4(offset.x, -offset.x, offset.y, -offset.y), 0.0);
}
