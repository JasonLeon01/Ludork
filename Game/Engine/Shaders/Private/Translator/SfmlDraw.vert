
layout(std140, binding = 0) uniform SFMLDraw {
    mat4 sf_ModelViewProjectionMatrix;
    vec4 sf_TextureTransform;
    mat4 sf_ModelViewMatrix;
    mat4 sf_ProjectionMatrix;
    vec4 sf_TargetSize;
};
#define sf_TextureMatrix mat4(vec4(sf_TextureTransform.x,0.0,0.0,0.0),vec4(0.0,sf_TextureTransform.y,0.0,0.0),vec4(0.0,0.0,1.0,0.0),vec4(sf_TextureTransform.zw,0.0,1.0))
