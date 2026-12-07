
vec2 ludorkTextureCoordinate(vec2 uv, vec4 transform) { return uv * transform.xy + transform.zw; }
vec3 ludorkTextureCoordinate(vec3 uv, vec4 transform) { return vec3(uv.xy * transform.xy + transform.zw * uv.z, uv.z); }
vec4 ludorkTextureCoordinate(vec4 uv, vec4 transform) { return vec4(uv.xy * transform.xy + transform.zw * uv.w, uv.zw); }
ivec2 ludorkTexelCoordinate(ivec2 pixel, int height, vec4 transform) { return ivec2(pixel.x, transform.y < 0.0 ? height - 1 - pixel.y : pixel.y); }
