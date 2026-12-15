
    vec3 color = litBaseColor(surface.BaseColor, weight, gl_FragCoord.xy / u_targetSize, true);
// LUDORK_REFLECTION
    fragmentColor = vec4(clamp((color + surface.Emission) * tint.rgb, 0.0, 1.0), alpha);
