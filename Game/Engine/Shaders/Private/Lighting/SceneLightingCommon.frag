
uniform sampler2D sceneAmbientLight;
uniform sampler2D sceneDirectLight;
uniform vec2 sceneTargetSize;
uniform float sceneLightingEnabled;
vec3 applySceneLighting(vec3 color) {
    if (sceneLightingEnabled < 0.5) return color;
    vec2 sceneUv = gl_FragCoord.xy / sceneTargetSize;
    vec3 light = clamp(LUDORK_SAMPLE_TEXTURE(sceneAmbientLight, sceneUv).rgb + LUDORK_SAMPLE_TEXTURE(sceneDirectLight, sceneUv).rgb, 0.0, 1.0);
    return color * light;
}
