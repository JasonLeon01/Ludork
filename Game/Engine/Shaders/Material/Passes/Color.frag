
    vec3 light = vec3(1.0);
    if (u_lighting > 0.5) {
        vec2 uv = gl_FragCoord.xy / u_targetSize;
        vec3 ambient = u_useAmbientTexture > 0.5 ? texture(u_ambientLight, uv).rgb : u_uniformAmbient;
        light = clamp(ambient + texture(u_directLight, uv).rgb, 0.0, 1.0);
    }
    vec3 color = surface.BaseColor * mix(vec3(1.0), light, weight);
// LUDORK_REFLECTION
    fragmentColor = vec4(clamp((color + surface.Emission) * tint.rgb, 0.0, 1.0), alpha);
