#version 150 core
#define INPUT in
#define VARYING out

INPUT vec2 a0;
void main() { gl_Position = vec4(a0 * 2.0, 0.0, 1.0); }
