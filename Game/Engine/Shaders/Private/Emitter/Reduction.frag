#version 150 core
#define VARYING in
#define SAMPLE texture
out vec4 outputColour;
#define OUTPUT outputColour

uniform sampler2D source;
uniform float side;
vec4 countAt(vec2 pixel) {
    return floor(SAMPLE(source, pixel / side) * 255.0 + vec4(0.5));
}
void main() {
    vec2 pixel = floor(gl_FragCoord.xy) * 2.0 + vec2(0.5);
    vec4 value = countAt(pixel) + countAt(pixel + vec2(1.0, 0.0))
               + countAt(pixel + vec2(0.0, 1.0)) + countAt(pixel + vec2(1.0));
    value.y += floor(value.x / 256.0);
    value.x = mod(value.x, 256.0);
    value.z += floor(value.y / 256.0);
    value.y = mod(value.y, 256.0);
    value.w += floor(value.z / 256.0);
    value.z = mod(value.z, 256.0);
    OUTPUT = value / 255.0;
}
