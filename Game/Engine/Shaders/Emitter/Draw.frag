#version 150 core
#define IN in
#define TEX texture
out vec4 resultColour;
#define RESULT resultColour
// LUDORK_SCENE_LIGHTING
IN vec4 vUv;
IN float vFrameMix;
IN vec4 vColour;
uniform sampler2D uImage;
uniform vec2 uPremultiply;
void main() {
    bool premultipliedSource = uPremultiply.x > 0.5;
    bool premultiplyOutput = uPremultiply.y > 0.5;
    vec4 pixel = TEX(uImage,vUv.xy);
    if (vFrameMix > 0.0) {
        vec4 nextPixel = TEX(uImage,vUv.zw);
        if (!premultipliedSource) {
            pixel.rgb *= pixel.a;
            nextPixel.rgb *= nextPixel.a;
        }
        pixel = mix(pixel,nextPixel,vFrameMix);
        if (!premultipliedSource && !premultiplyOutput && pixel.a > 0.0) pixel.rgb /= pixel.a;
    } else if (premultiplyOutput) {
        pixel.rgb *= pixel.a;
    }
    pixel *= vColour;
    if (premultipliedSource || premultiplyOutput) pixel.rgb *= vColour.a;
    RESULT = vec4(applySceneLighting(pixel.rgb),pixel.a);
}
