#version 150 core
// LUDORK_COMMON

OUT vec4 vUv;
OUT float vFrameMix;
#ifdef LUDORK_DISTORTION
OUT vec4 vLocal;
OUT vec4 vAxes;
OUT float vWeight;
uniform vec2 uScreenAxes;
#else
OUT vec4 vColour;
#endif
uniform mat4 uProjection, uHost;
uniform float uWorld, uFrameRate, uFrameCount, uFrameLoop, uRandomFrame;
uniform float uRandomColour;
uniform vec2 uGrid, uFrameOptions;
uniform vec4 uAlignment;
uniform vec4 uRect;
uniform vec4 uTint;
vec2 frameUv(float frame) {
    vec2 cell = vec2(mod(frame,uGrid.x),floor(frame/uGrid.x));
    return uRect.xy + (cell + corner + vec2(0.5)) / uGrid * uRect.zw;
}
void animateSheet(float age) {
    float start = uRandomFrame > 0.5 ? floor(a2.z * uFrameCount) : 0.0;
    bool loop = uFrameLoop > 0.5;
    bool blend = uFrameOptions.y > 0.5;
    float offset = a1.x * uFrameRate;
    if (uFrameOptions.x > 0.5) {
        float span = loop ? uFrameCount : uFrameCount - start - (blend ? 1.0 : 0.0);
        offset = age * span;
    }
    float frame = start + floor(offset);
    frame = loop ? mod(frame,uFrameCount) : min(frame,uFrameCount-1.0);
    vUv.xy = frameUv(frame);
    vUv.zw = vUv.xy;
    vFrameMix = 0.0;
    if (blend && (loop || frame < uFrameCount-1.0)) {
        vUv.zw = frameUv(frame + 1.0 < uFrameCount ? frame + 1.0 : 0.0);
        vFrameMix = fract(offset);
    }
}
vec2 orientSprite(vec2 point, float rotation, vec2 unitCorner) {
    mat2 basis = mat2(a5.xy,a5.zw);
    if (uAlignment.x < 0.5) {
        rotation += a1.z;
        point = mat2(cos(rotation),sin(rotation),-sin(rotation),cos(rotation))*point;
        return uWorld > 0.5 ? basis * point : point;
    }
    bool horizontal = uAlignment.x < 1.5;
    vec2 axis = horizontal ? basis[0] : basis[1];
    float scale = length(axis);
    point = basis * point;
    if (scale > 0.0) {
        axis /= scale;
        point = mat2(axis.x,-axis.y,axis.y,axis.x) * point;
        float stretch = a2.w * uAlignment.y;
        if (uAlignment.z > 0.0) stretch = min(stretch,uAlignment.z);
        point.x += (horizontal ? unitCorner.x : unitCorner.y) * stretch;
    }
    vec2 forward = mat2(cos(rotation),sin(rotation),-sin(rotation),cos(rotation)) * a1.zw;
    return mat2(forward,vec2(-forward.y,forward.x)) * point;
}
#ifdef LUDORK_DISTORTION
vec2 screenAxis(vec2 axis, float rotation) {
    vec2 oriented = orientSprite(axis, rotation, vec2(0.0));
    if (uWorld < 0.5) oriented = mat2(uHost) * oriented;
    vec2 projected = (mat2(uProjection) * oriented) * uScreenAxes;
    float scale = length(projected);
    return scale > 0.0 ? projected / scale : vec2(0.0);
}
#endif
void main() {
    float age = clamp(a1.x/a1.y,0.0,1.0);
    vec4 transformCurve=sampleCurves(age,0.0);
    vec2 dimensions = a2.xy*transformCurve.yz*uAlignment.w;
    float rotation = transformCurve.w*DEGREES_TO_RADIANS;
    vec2 point = orientSprite(corner*dimensions, rotation, corner);
    vec2 position;
    if (uWorld > 0.5) position=a0.xy+point;
    else position=(uHost*vec4(a0.xy+point,0.0,1.0)).xy;
    gl_Position=a1.x < 0.0 ? vec4(2.0,2.0,0.0,1.0) : uProjection*vec4(position,0.0,1.0);
    animateSheet(age);
    vec4 colour = sampleCurves(age,1.0);
    if (uRandomColour > 0.5) colour = mix(colour,sampleCurves(age,2.0),a4.z);
#ifdef LUDORK_DISTORTION
    vLocal = vec4(corner * 2.0, a1.x, a2.z);
    vAxes = vec4(1.0,0.0,0.0,1.0);
    if (uScreenAxes.x != 0.0) {
        vAxes = vec4(screenAxis(vec2(sign(dimensions.x),0.0),rotation),
                     screenAxis(vec2(0.0,sign(dimensions.y)),rotation));
    }
    vWeight = sampleCurves(age,3.0).y * a3.a * colour.a * uTint.a;
#else
    vColour=a3*colour*uTint;
#endif
}
