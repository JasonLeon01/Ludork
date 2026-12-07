#version 150 core
in vec4 sf_TexCoord0;
out vec4 fragmentColor;
uniform sampler2D sf_Texture;
void main() {
    vec4 pixel = texture(sf_Texture, sf_TexCoord0.xy);
    vec3 encoded = mix(1.055 * pow(pixel.rgb, vec3(1.0 / 2.4)) - 0.055,
                       pixel.rgb * 12.92, lessThanEqual(pixel.rgb, vec3(0.0031308)));
    fragmentColor = vec4(encoded, pixel.a);
}
