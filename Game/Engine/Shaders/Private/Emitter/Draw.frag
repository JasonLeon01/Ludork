#version 150 core
#define IN in
#define TEX texture
out vec4 resultColour;
#define RESULT resultColour
// LUDORK_SCENE_LIGHTING
IN vec2 vUv; IN vec4 vColour; uniform sampler2D uImage; void main(){ vec4 pixel=TEX(uImage,vUv)*vColour; RESULT=vec4(applySceneLighting(pixel.rgb),pixel.a); }
