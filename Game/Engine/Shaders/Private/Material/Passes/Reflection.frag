
    if (u_reflection > 0.5 && reflection > 0.0 && weight > 0.0) {
        vec4 reflected = materialReflection(reflection * weight);
        color = mix(color, reflected.rgb, reflected.a);
    }
