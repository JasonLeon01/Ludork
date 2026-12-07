#version 150 core
in vec4 sf_FrontColor;
in vec4 sf_TexCoord0;
uniform sampler2D sf_Texture;
uniform bool sf_TextureEnabled;
out vec4 fragmentColor;
void main() {
    fragmentColor = sf_TextureEnabled ? texture(sf_Texture, sf_TexCoord0.xy) * sf_FrontColor : sf_FrontColor;
}
