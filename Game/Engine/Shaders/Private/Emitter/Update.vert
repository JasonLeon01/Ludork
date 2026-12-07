#version 150 core
// LUDORK_COMMON
// LUDORK_OUTPUTS
uniform vec4 uTrack[LUDORK_TRACK_COUNT];

uniform float uDelta, uReset, uSeed, uBirthStart, uBirthCount, uDraining;
uniform vec2 uShapeScale, uMotion;
uniform mat4 uHost;
const float FULL_CIRCLE_RADIANS = 6.283185307;
const float RANDOM_STATE_MULTIPLIER = 251.0;
const float RANDOM_STATE_INCREMENT = 13849.0;
const float PARTICLE_ID_SEED_MULTIPLIER = 239.0;
const float RANDOM_BYTE_RADIX = 256.0;
const vec3 RANDOM_MIX_SCALES = vec3(13.17,17.71,23.43);
const vec3 RANDOM_FOLD_OFFSETS = vec3(3.11,7.31,5.97);
const float RANDOM_FOLD_SCALE = 11.13;
const float MINIMUM_RADIAL_DISTANCE = 0.0001;
float randomValue(inout float state) {
    state = mod(state * RANDOM_STATE_MULTIPLIER + RANDOM_STATE_INCREMENT, LUDORK_EMITTER_SEED_MODULUS);
    vec2 bytes = vec2(mod(state,RANDOM_BYTE_RADIX),floor(state/RANDOM_BYTE_RADIX)) / RANDOM_BYTE_RADIX;
    vec3 mixed = fract(vec3(bytes,bytes.x+bytes.y)*RANDOM_MIX_SCALES);
    float folded = dot(mixed,mixed.yzx+RANDOM_FOLD_OFFSETS);
    return fract((mixed.x+folded)*(mixed.y+folded)+mixed.z*RANDOM_FOLD_SCALE);
}
void main() {
    float uCapacity = uTrack[0].x, uResident = uTrack[0].y, uLoop = uTrack[0].z, uWorld = uTrack[0].w;
    float uShape = uTrack[1].x, uRadius = uTrack[1].y, uInnerRadius = uTrack[1].z, uDirection = uTrack[1].w;
    float uSpread = uTrack[2].x, uDamping = uTrack[2].y, uRadial = uTrack[2].z, uTangential = uTrack[2].w;
    vec2 uLifetime = uTrack[3].xy, uSpeed = uTrack[3].zw;
    vec2 uSizeMin = uTrack[4].xy, uSizeMax = uTrack[4].zw;
    vec2 uRotation = uTrack[5].xy, uAngular = uTrack[5].zw;
    vec2 uExtent = uTrack[6].xy, uGravity = uTrack[6].zw;
    vec4 uColourMin = uTrack[7], uColourMax = uTrack[8];
    float id = corner;
    s0=a0; s1=a1; s2=a2; s3=a3; s4=a4; s5=a5;
    if (uReset > 0.5) {
        s0=vec4(0.0); s1=vec4(-1.0,1.0,0.0,0.0);
        s2=vec4(0.0,0.0,0.0,id); s3=vec4(0.0); s4=vec4(0.0); s5=vec4(1.0,0.0,0.0,1.0);
    } else {
        float birthIndex = mod(id - uBirthStart + uCapacity, uCapacity);
        bool born = birthIndex < uBirthCount;
        bool recycle = uResident > 0.5 && uLoop > 0.5 && uDraining < 0.5 && s1.x >= 0.0 && s1.x + uDelta >= s1.y;
        if (born || recycle) {
            float generation = born ? mod(uSeed + floor(id / LUDORK_EMITTER_SEED_MODULUS), LUDORK_EMITTER_SEED_MODULUS) : mod(s4.w + 1.0, LUDORK_EMITTER_SEED_MODULUS);
            float seed = mod(mod(id,LUDORK_EMITTER_SEED_MODULUS) * PARTICLE_ID_SEED_MULTIPLIER + generation,LUDORK_EMITTER_SEED_MODULUS);
            float r1=randomValue(seed), r2=randomValue(seed), r3=randomValue(seed), r4=randomValue(seed);
            float r5=randomValue(seed), r6=randomValue(seed), r7=randomValue(seed), r8=randomValue(seed);
            float r9=randomValue(seed), r10=randomValue(seed), r11=randomValue(seed), r12=randomValue(seed);
            float r13=randomValue(seed), r14=randomValue(seed), r15=randomValue(seed), r16=randomValue(seed);
            float angle = r1 * FULL_CIRCLE_RADIANS;
            float radius = sqrt(mix(uShape == LUDORK_EMITTER_SHAPE_RING ? uInnerRadius*uInnerRadius : 0.0, uRadius*uRadius, r2));
            vec2 p = vec2(0.0);
            if (uShape == LUDORK_EMITTER_SHAPE_DISK || uShape == LUDORK_EMITTER_SHAPE_RING) p = vec2(cos(angle),sin(angle)) * radius;
            else if (uShape == LUDORK_EMITTER_SHAPE_RECTANGLE) p = vec2(r3-0.5,r4-0.5)*uExtent;
            else if (uShape == LUDORK_EMITTER_SHAPE_LINE) p = vec2((r3-0.5)*uExtent.x,0.0);
            p *= uShapeScale;
            angle = (uDirection + (r5*2.0-1.0)*uSpread) * DEGREES_TO_RADIANS;
            vec2 velocity = vec2(cos(angle),sin(angle))*mix(uSpeed.x,uSpeed.y,r6);
            s5=vec4(1.0,0.0,0.0,1.0);
            if (uWorld > 0.5) {
                p = (uHost*vec4(p,0.0,1.0)).xy;
                if (born) p -= uMotion * (1.0 - (birthIndex + 0.5) / max(uBirthCount,1.0));
                velocity = (uHost*vec4(velocity,0.0,0.0)).xy;
                s5 = vec4(uHost[0].xy,uHost[1].xy);
            }
            s0=vec4(p,velocity);
            s1=vec4(0.0,mix(uLifetime.x,uLifetime.y,r7),
                    mix(uRotation.x,uRotation.y,r8)*DEGREES_TO_RADIANS,
                    mix(uAngular.x,uAngular.y,r9)*DEGREES_TO_RADIANS);
            s2=vec4(mix(uSizeMin,uSizeMax,vec2(r10,r11)),r12,id);
            s3=mix(uColourMin,uColourMax,vec4(r13,r14,r15,r16));
            s4=vec4(uWorld > 0.5 ? (uHost*vec4(0.0,0.0,0.0,1.0)).xy : vec2(0.0),seed,generation);
        }
        if (s1.x >= 0.0) {
            float dt = uDelta;
            if (born) dt *= 1.0 - (birthIndex + 0.5) / max(uBirthCount,1.0);
            s1.x += dt;
            if (s1.x >= s1.y && uResident > 0.5 && uLoop > 0.5 && uDraining < 0.5) s1.x=mod(s1.x,s1.y);
            if (s1.x >= s1.y) s1.x = -1.0;
            else {
                vec2 radial = s0.xy-s4.xy;
                float distance = length(radial);
                radial = distance > MINIMUM_RADIAL_DISTANCE ? radial/distance : vec2(0.0);
                s0.zw += (uGravity + radial*uRadial + vec2(-radial.y,radial.x)*uTangential)*dt;
                s0.zw *= exp(-uDamping*dt);
                s0.xy += s0.zw * sampleCurves(s1.x/s1.y,0.0).x * dt;
                s1.z += s1.w * dt;
            }
        }
    }
}
