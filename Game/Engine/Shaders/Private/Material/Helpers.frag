uniform sampler2D u_texture;
uniform vec4 u_tint;
uniform float u_premultipliedSource;
vec2 materialFrameSize() {
    return u_tile > 0.5 ? vec2(u_cellSize) : abs(u_textureRect.zw);
}
vec2 materialFrameOrigin() {
    return u_tile > 0.5 ? floor(v_tileSample.xy / u_cellSize) * u_cellSize : u_textureRect.xy;
}
vec2 materialFrameExtent() {
    return u_tile > 0.5 ? vec2(u_cellSize) : u_textureRect.zw;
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
uniform sampler2D u_surfaceMask;
uniform vec3 u_uniformAmbient;
uniform float u_useAmbientTexture;
uniform vec2 u_targetSize;
uniform vec4 u_worldView;
uniform vec2 u_viewSinCos;
uniform float u_lighting;
uniform float u_reflection;
vec2 worldToScreen(vec2 world) {
    vec2 delta = world - (u_worldView.xy + u_worldView.zw * 0.5);
    vec2 unrotated = vec2(delta.x * u_viewSinCos.y + delta.y * u_viewSinCos.x,
                         -delta.x * u_viewSinCos.x + delta.y * u_viewSinCos.y);
    vec2 topLeft = unrotated / u_worldView.zw + vec2(0.5);
    return vec2(topLeft.x, 1.0 - topLeft.y);
}
vec4 materialReflection(float strength) {
    if (u_reflection < 0.5 || strength <= 0.0) return vec4(0.0);
    vec2 cell = floor(v_worldPosition / u_cellSize);
    if (cell.y <= 0.0) return vec4(0.0);
    vec2 local = fract(v_worldPosition / u_cellSize);
    vec2 sourceWorld = (cell + vec2(0.0, -1.0) + vec2(local.x, 1.0-local.y)) * u_cellSize;
    vec2 uv = worldToScreen(sourceWorld);
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec4(0.0);
    vec4 source = texture(u_reflectionSource, uv);
    vec4 mask = texture(u_surfaceMask, uv);
    float block = mask.a > 0.0 ? clamp(mask.r / mask.a, 0.0, 1.0) : 0.0;
    if (source.a > 0.0) source.rgb /= source.a;
    return vec4(source.rgb, clamp(strength * block * source.a, 0.0, 1.0));
}
