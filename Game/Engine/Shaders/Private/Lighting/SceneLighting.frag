#version 150 core
in vec4 sf_FrontColor;
in vec4 sf_TexCoord0;
out vec4 fragmentColor;
vec4 sampleTexture(sampler2D image, vec2 uv) { return texture(image, uv); }
uniform sampler2D texture;
// LUDORK_SCENE_LIGHTING
void main() {
    vec4 pixel = sampleTexture(texture, sf_TexCoord0.xy) * sf_FrontColor;
    fragmentColor = vec4(applySceneLighting(pixel.rgb), pixel.a);
}
