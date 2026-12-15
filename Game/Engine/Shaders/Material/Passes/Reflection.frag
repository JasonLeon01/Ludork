
    if (u_reflection > 0.5) {
        if (any(lessThan(v_worldPosition, u_reflectionBounds.xy)) ||
            any(greaterThanEqual(v_worldPosition, u_reflectionBounds.zw))) discard;
        bool receiving = surface.ReflectionUpwards ? v_worldPosition.y <= u_reflectionAxis
                                                  : v_worldPosition.y >= u_reflectionAxis;
        float strength = clamp(surface.ReflectionStrength, 0.0, 1.0);
        if (receiving && strength > 0.0 && alpha > 0.0 && original.a > 0.0) {
            vec2 uv = (v_worldPosition - u_reflectionBounds.xy) / (u_reflectionBounds.zw - u_reflectionBounds.xy);
            vec4 reflected = texture(u_reflectionSource, vec2(uv.x, 1.0 - uv.y));
            float amount = strength * (min(original.a, alpha) / alpha);
            color = color * (1.0 - amount * reflected.a) + amount * reflected.rgb;
        }
    }
