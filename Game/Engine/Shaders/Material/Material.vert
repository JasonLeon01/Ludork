#version 150 core
in vec4 sf_Vertex;
in vec4 sf_Color;
in vec4 sf_MultiTexCoord0;
uniform mat4 sf_ModelViewProjectionMatrix;
uniform mat4 sf_TextureMatrix;
uniform mat4 u_worldTransform;
// LUDORK_VARYINGS

// LUDORK_COMMON
// LUDORK_UNIFORMS
// LUDORK_SPRITE_INSTANCES

void main() {
    v_texCoord = (sf_TextureMatrix * sf_MultiTexCoord0).xy;
    v_tileSample = vec4(sf_MultiTexCoord0.xy, sf_TextureMatrix[0][0], sf_TextureMatrix[1][1]);
    v_tint = sf_Color;
    v_localPosition = sf_Vertex.xy;
    v_worldPosition = (u_worldTransform * sf_Vertex).xy;
// LUDORK_SPRITE_INPUT
    MaterialSurface surface;
    surface.VertexOffset = vec2(0.0);
// LUDORK_BODY

    vec4 position = sf_Vertex;
    position.xy += LUDORK_VERTEX_OFFSET;
    gl_Position = sf_ModelViewProjectionMatrix * position;
    v_worldPosition = (u_worldTransform * position).xy;
}
