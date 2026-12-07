#version 150 core
#define VARYING in
#define SAMPLE texture
out vec4 outputColour;
#define OUTPUT outputColour

VARYING float alive;
void main() { OUTPUT = vec4(alive / 255.0, 0.0, 0.0, 0.0); }
