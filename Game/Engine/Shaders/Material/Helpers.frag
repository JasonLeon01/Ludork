uniform sampler2D u_texture;
uniform vec4 u_tint;
uniform float u_hue;
uniform float u_opacity;
uniform float u_lightBlock;
uniform float u_lightingWeight;
uniform float u_premultipliedSource;
vec2 materialFrameSize() {
    return u_tile > 0.5 ? vec2(u_cellSize) : abs(LUDORK_FRAME_RECT.zw);
}
vec2 materialFrameOrigin() {
    return u_tile > 0.5 ? floor(v_tileSample.xy / u_cellSize) * u_cellSize : LUDORK_FRAME_RECT.xy;
}
vec2 materialFrameExtent() {
    return u_tile > 0.5 ? vec2(u_cellSize) : LUDORK_FRAME_RECT.zw;
}
vec2 materialUV() {
    vec2 pixel = u_tile > 0.5 ? v_tileSample.xy : v_texCoord * u_textureSize;
    return (pixel - materialFrameOrigin()) / materialFrameExtent();
}
vec4 sampleOriginalSprite() {
    vec4 sampled = texture(u_texture, v_texCoord);
    if (u_premultipliedSource > 0.5 && sampled.a > 0.0) sampled.rgb /= sampled.a;
    return sampled;
}
vec4 sampleSprite(vec2 uv) {
    vec2 size = materialFrameSize();
    vec2 halfPixel = vec2(0.5) / size;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec4(0.0);
    uv = clamp(uv, halfPixel, vec2(1.0) - halfPixel);
    vec2 pixel = materialFrameOrigin() + uv * materialFrameExtent();
    vec2 coord = u_tile > 0.5 ? v_texCoord + (pixel - v_tileSample.xy) * v_tileSample.zw : pixel / u_textureSize;
    vec4 sampled = texture(u_texture, coord);
    if (u_premultipliedSource > 0.5 && sampled.a > 0.0) sampled.rgb /= sampled.a;
    return sampled;
}
uniform sampler2D u_ambientLight;
uniform sampler2D u_directLight;
uniform sampler2D u_reflectionSource;
uniform vec4 u_reflectionBounds;
uniform float u_reflectionAxis;
uniform vec3 u_uniformAmbient;
uniform float u_useAmbientTexture;
uniform vec2 u_targetSize;
uniform float u_lighting;
uniform float u_reflection;
uniform mat4 u_worldToLightUV;

vec3 litBaseColor(vec3 base, float weight, vec2 uv, bool inView) {
    if (u_lighting <= 0.5 || weight <= 0.0) return base;
    vec3 light = u_useAmbientTexture > 0.5
        ? texture(u_ambientLight, gl_FragCoord.xy / u_targetSize).rgb
        : u_uniformAmbient;
    if (inView) {
        light = clamp(light + texture(u_directLight, uv).rgb, 0.0, 1.0);
    }
    return base * mix(vec3(1.0), light, weight);
}
