
vec4 ludorkFragmentCoordinate() {
    return vec4(gl_FragCoord.x, sf_TargetSize.y - gl_FragCoord.y, gl_FragCoord.zw);
}
float ludorkDerivativeY(float value) { return -dFdy(value); }
vec2 ludorkDerivativeY(vec2 value) { return -dFdy(value); }
vec3 ludorkDerivativeY(vec3 value) { return -dFdy(value); }
vec4 ludorkDerivativeY(vec4 value) { return -dFdy(value); }
