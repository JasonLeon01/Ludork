
#version 150 core
out vec4 fragmentColor;
in vec4 sf_FrontColor;
in vec4 sf_TexCoord0;
vec4 sampleTexture(sampler2D image, vec2 uv) { return texture(image, uv); }
uniform sampler2D texture;
void main()
{
    vec4 source = sampleTexture(texture, sf_TexCoord0.xy);
    fragmentColor = vec4(source.r, 0.0, source.b, source.a) * sf_FrontColor;
}
