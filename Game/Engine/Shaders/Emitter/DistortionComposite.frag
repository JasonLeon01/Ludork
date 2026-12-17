#version 150 core
in vec4 sf_TexCoord0;
out vec4 fragmentColor;
uniform sampler2D uScene;
uniform sampler2D uVectors;
uniform vec2 uDisplacement;

void main() {
    vec2 uv = sf_TexCoord0.xy;
    vec4 field = texture(uVectors, uv);
    vec2 offset = (field.rb - field.ga) * uDisplacement;
    fragmentColor = texture(uScene, clamp(uv - offset, 0.0, 1.0));
}
