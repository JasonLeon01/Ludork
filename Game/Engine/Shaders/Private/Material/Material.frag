#version 150 core
out vec4 fragmentColor;
// LUDORK_VARYINGS

// LUDORK_COMMON
// LUDORK_UNIFORMS

// LUDORK_HELPERS

void main() {
    vec4 original = sampleOriginalSprite();
    MaterialSurface surface;
    surface.BaseColor = original.rgb;
    surface.Alpha = original.a;
    surface.Emission = vec3(0.0);
    surface.LightingWeight = 1.0;
    surface.LightBlock = 0.0;
    surface.ReflectionStrength = 0.0;
    surface.VertexOffset = vec2(0.0);
// LUDORK_BODY

    vec4 tint = v_tint * u_tint;
    float alpha = clamp(surface.Alpha * tint.a, 0.0, 1.0);
    float block = clamp(surface.LightBlock, 0.0, 1.0);
    float weight = clamp(surface.LightingWeight, 0.0, 1.0);
    float reflection = clamp(surface.ReflectionStrength, 0.0, 1.0);
// LUDORK_PASS
}
