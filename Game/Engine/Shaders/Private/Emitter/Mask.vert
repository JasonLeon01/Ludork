#version 150 core
#define INPUT in
#define VARYING out

INPUT float a0;
INPUT float corner;
uniform float side;
uniform vec2 baseSlot;
VARYING float alive;
void main() {
    float x = mod(corner, side) + baseSlot.x;
    float y = floor(corner / side) + baseSlot.y + floor(x / side);
    vec2 pixel = vec2(mod(x, side), y) + vec2(0.5);
    gl_Position = vec4(pixel * (2.0 / side) - vec2(1.0), 0.0, 1.0);
    gl_PointSize = 1.0;
    alive = step(0.0, a0);
}
