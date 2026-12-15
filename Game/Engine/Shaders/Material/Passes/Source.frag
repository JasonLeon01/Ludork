    vec2 uv = (u_worldToLightUV * vec4(v_worldPosition, 0.0, 1.0)).xy;
    bool inView = all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));
    vec3 color = litBaseColor(surface.BaseColor, weight, uv, inView);
    fragmentColor = vec4(clamp((color + surface.Emission) * tint.rgb, 0.0, 1.0), alpha);
