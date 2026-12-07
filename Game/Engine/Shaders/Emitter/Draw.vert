#version 150 core
// LUDORK_COMMON

OUT vec2 vUv;
OUT vec4 vColour;
uniform mat4 uProjection, uHost;
uniform float uWorld, uFrameRate, uFrameCount, uFrameLoop, uRandomFrame;
uniform vec2 uGrid;
uniform vec4 uRect;
uniform vec4 uTint;
void main() {
    vec4 transformCurve=sampleCurves(a1.x/a1.y,0.0);
    float rotation=a1.z + transformCurve.w*DEGREES_TO_RADIANS;
    vec2 point=corner*a2.xy*transformCurve.yz;
    point=mat2(cos(rotation),sin(rotation),-sin(rotation),cos(rotation))*point;
    vec2 position;
    if (uWorld > 0.5) position=a0.xy+mat2(a5.xy,a5.zw)*point;
    else position=(uHost*vec4(a0.xy+point,0.0,1.0)).xy;
    gl_Position=a1.x < 0.0 ? vec4(2.0,2.0,0.0,1.0) : uProjection*vec4(position,0.0,1.0);
    float frame=floor(a1.x*uFrameRate)+(uRandomFrame>0.5?floor(a2.z*uFrameCount):0.0);
    frame=uFrameLoop>0.5?mod(frame,uFrameCount):min(frame,uFrameCount-1.0);
    vec2 cell=vec2(mod(frame,uGrid.x),floor(frame/uGrid.x));
    vUv=uRect.xy+(cell+corner+vec2(0.5))/uGrid*uRect.zw;
    vColour=a3*sampleCurves(a1.x/a1.y,1.0)*uTint;
}
