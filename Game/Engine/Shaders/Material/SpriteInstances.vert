uniform sampler2D u_instanceData;
uniform float u_instanceBatch;

mat2 prepareSpriteInstance() {
    v_instanceRect = u_textureRect;
    if (u_instanceBatch < 0.5) return mat2(1.0);

    int first = int(sf_MultiTexCoord0.x) * 2;
    int width = textureSize(u_instanceData, 0).x;
    ivec2 record = ivec2(first % width, first / width);
    v_instanceRect = texelFetch(u_instanceData, record, 0);
    vec4 basis = texelFetch(u_instanceData, record + ivec2(1, 0), 0);

    int corner = int(sf_MultiTexCoord0.y);
    vec2 uv = vec2(corner >> 1, corner & 1);
    vec2 pixel = v_instanceRect.xy + uv * v_instanceRect.zw;
    v_texCoord = (sf_TextureMatrix * vec4(pixel, 0.0, 1.0)).xy;
    v_localPosition = uv * abs(v_instanceRect.zw);
    return mat2(basis.xy, basis.zw);
}
