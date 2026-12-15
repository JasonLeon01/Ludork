uniform float u_time;
uniform vec2 u_textureSize;
uniform vec4 u_textureRect;
uniform float u_tile;
uniform float u_cellSize;
struct MaterialSurface {
    vec3 BaseColor;
    float Alpha;
    vec3 Emission;
    float LightingWeight;
    float LightBlock;
    float ReflectionStrength;
    bool ReflectionUpwards;
    vec2 VertexOffset;
};
vec3 hueShift(vec3 color, float degrees) {
    if (abs(degrees) < 0.0001) return color;
    vec4 K = vec4(0.0, -0.3333333333, 0.6666666667, -1.0);
    vec4 p = mix(vec4(color.bg, K.wz), vec4(color.gb, K.xy), step(color.b, color.g));
    vec4 q = mix(vec4(p.xyw, color.r), vec4(color.r, p.yzx), step(p.x, color.r));
    float d = q.x - min(q.w, q.y);
    vec3 hsv = vec3(abs(q.z + (q.w - q.y) / (6.0 * d + 0.0000001)), d / (q.x + 0.0000001), q.x);
    hsv.x = fract(hsv.x + degrees / 360.0);
    vec3 rgb = abs(fract(hsv.xxx + vec3(0.0, 0.6666666667, 0.3333333333)) * 6.0 - 3.0);
    return hsv.z * mix(vec3(1.0), clamp(rgb - 1.0, 0.0, 1.0), hsv.y);
}
