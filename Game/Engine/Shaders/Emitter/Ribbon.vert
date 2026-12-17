#version 150 core
// LUDORK_COMMON

uniform mat4 uProjection;
OUT vec4 vUv;
#ifdef LUDORK_DISTORTION
OUT vec4 vLocal;
OUT vec4 vAxes;
OUT float vWeight;
uniform vec2 uScreenAxes;
uniform float uTime;

vec2 screenAxis(vec2 axis) {
    vec2 projected = (mat2(uProjection) * axis) * uScreenAxes;
    float scale = length(projected);
    return scale > 0.0 ? projected / scale : vec2(0.0);
}
#else
OUT vec4 vColour;
#endif
uniform float uHalfWidth, uRandomColour;
uniform vec4 uTint, uInnerColour, uOuterColour, uColourMin, uColourMax;

void main() {
    float age = a1.z;
    float side = a2.x;
    float weight = a2.y;
    vec4 appearance = sampleCurves(age,3.0);
    vec2 point = a0.xy + a0.zw * (uHalfWidth * max(0.0, appearance.z) * side);
    gl_Position = uProjection * vec4(point,0.0,1.0);
    vUv = vec4(a1.w,0.5 + side * 0.5,0.0,0.0);
    vec4 colour = sampleCurves(age,1.0);
    if (uRandomColour > 0.5) colour = mix(colour,sampleCurves(age,2.0),weight);
    colour *= mix(uColourMin,uColourMax,weight) * uTint;
    colour *= mix(uInnerColour,uOuterColour,vUv.y);
#ifdef LUDORK_DISTORTION
    vLocal = vec4(a1.w,side,uTime,weight);
    vAxes = vec4(1.0,0.0,0.0,1.0);
    if (uScreenAxes.x != 0.0) {
        vAxes = vec4(screenAxis(a1.xy),screenAxis(a0.zw));
    }
    vWeight = appearance.y * colour.a;
#else
    vColour = colour;
#endif
}
