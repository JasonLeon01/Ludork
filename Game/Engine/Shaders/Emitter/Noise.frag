const float RANDOM_BYTE_RADIX = 256.0;
vec2 noiseCorner(vec2 cell) {
    vec3 v = fract(cell.xyx * vec3(0.1031, 0.1030, 0.0973));
    v += dot(v, v.yzx + 33.33);
    return fract((v.xx + v.yz) * v.zy) * 2.0 - 1.0;
}
vec2 noiseField(vec2 p, float seed, bool curl) {
    vec2 cell = floor(p) + vec2(mod(seed, RANDOM_BYTE_RADIX), floor(seed / RANDOM_BYTE_RADIX));
    vec2 t = fract(p);
    vec2 w = t*t*(3.0-2.0*t);
    vec2 a = noiseCorner(cell);
    vec2 b = noiseCorner(cell + vec2(1.0,0.0));
    vec2 c = noiseCorner(cell + vec2(0.0,1.0));
    vec2 d = noiseCorner(cell + vec2(1.0,1.0));
    if (curl) {
        vec2 slope = 6.0*t*(1.0-t) * vec2(mix(b.x-a.x,d.x-c.x,w.y),mix(c.x-a.x,d.x-b.x,w.x));
        return vec2(slope.y,-slope.x) / 3.0;
    }
    return mix(mix(a,b,w.x),mix(c,d,w.x),w.y);
}
