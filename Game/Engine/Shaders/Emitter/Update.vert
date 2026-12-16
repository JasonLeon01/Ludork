#version 150 core
// LUDORK_COMMON
// LUDORK_OUTPUTS
uniform vec4 uTrack[LUDORK_TRACK_COUNT];

uniform float uDelta, uReset, uSeed, uBirthStart, uBirthCount, uDraining, uFieldTime;
uniform vec2 uShapeScale;
#ifdef LUDORK_CHILD_UPDATE
uniform mat4 uParentToChild;
uniform float uOnDeath, uParentTransformValid;
#else
uniform vec2 uMotion;
#endif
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
void applyFields(inout vec2 acceleration, inout vec2 displacement, float previousAge) {
    bool world = uTrack[0].w > 0.5;
    mat2 basis = mat2(s5.xy,s5.zw);
    int count = int(uTrack[9].x);
    for (int i = 0; i < LUDORK_FIELD_LIMIT; ++i) {
        if (i >= count) break;
        int slot = LUDORK_FIELD_START + i * LUDORK_FIELD_STRIDE;
        vec4 field = uTrack[slot];
        vec4 options = uTrack[slot + 1];
        if (field.x == LUDORK_FIELD_ATTRACTION || field.x == LUDORK_FIELD_VORTEX) {
            vec2 centre = field.yz;
            bool worldTarget = options.z > 0.5;
            if (world && !worldTarget) {
                centre = s4.xy + basis * centre;
#ifdef LUDORK_CHILD_UPDATE
            } else if (!world && !worldTarget) {
                centre += s4.xy;
#endif
            } else if (!world && worldTarget) {
                vec2 x = uHost[0].xy, y = uHost[1].xy;
                float det = x.x*y.y - x.y*y.x;
                if (det == 0.0) continue;
                centre = mat2(y.y,-x.y,-y.x,x.x) * (centre - uHost[3].xy) / det;
            }
            vec2 toward = centre - s0.xy;
            float distance = length(toward);
            float radius = options.x;
            if (distance <= MINIMUM_RADIAL_DISTANCE || (radius > 0.0 && distance >= radius)) continue;
            float attenuation = radius > 0.0 && options.y > 0.0 ? pow(1.0 - distance/radius, options.y) : 1.0;
            if (field.x == LUDORK_FIELD_VORTEX) toward = vec2(toward.y,-toward.x);
            acceleration += toward / distance * (field.w * attenuation);
        } else if (field.x == LUDORK_FIELD_NOISE || field.x == LUDORK_FIELD_CURL) {
            vec2 p = s0.xy / field.y + vec2(0.8,0.6) * (uFieldTime * field.z);
            float seed = uTrack[9].w + options.x * PARTICLE_ID_SEED_MULTIPLIER;
            acceleration += noiseField(p,seed,field.x == LUDORK_FIELD_CURL) * field.w;
        } else if (field.x == LUDORK_FIELD_SINE) {
            float phase = options.x;
            if (options.y > 0.5) {
                float seed = mod(mod(corner,LUDORK_EMITTER_SEED_MODULUS) * PARTICLE_ID_SEED_MULTIPLIER +
                                 s4.w + options.z + 1.0,LUDORK_EMITTER_SEED_MODULUS);
                phase += randomValue(seed) * FULL_CIRCLE_RADIANS;
            }
            vec2 offset = field.yz * (sin(s1.x * field.w + phase) - sin(previousAge * field.w + phase));
            displacement += world ? basis * offset : offset;
        }
    }
}
#ifdef LUDORK_CHILD_UPDATE
bool parentEvent(bool scheduled, out vec2 origin, out float generation) {
    bool previousAlive = parentPreviousAge >= 0.0;
    bool currentAlive = parentCurrentAge >= 0.0;
    bool recycled = !scheduled && previousAlive && currentAlive &&
                    parentPreviousGeneration != parentCurrentGeneration;
    bool birth = scheduled || recycled;
    bool death = recycled || (!currentAlive && (previousAlive || scheduled));
    bool usePrevious = uOnDeath > 0.5 && !scheduled;
    vec2 position = usePrevious ? parentPreviousPosition : parentCurrentPosition;
    origin = (uParentToChild * vec4(position,0.0,1.0)).xy;
    generation = mod(uSeed + (usePrevious ? parentPreviousGeneration : parentCurrentGeneration),
                     LUDORK_EMITTER_SEED_MODULUS);
    return uParentTransformValid > 0.5 && (uOnDeath > 0.5 ? death : (birth && uDraining < 0.5));
}
#endif
void main() {
    float uCapacity = uTrack[0].x, uResident = uTrack[0].y, uLoop = uTrack[0].z, uWorld = uTrack[0].w;
    float uShape = uTrack[1].x, uRadius = uTrack[1].y, uInnerRadius = uTrack[1].z, uDirection = uTrack[1].w;
    float uSpread = uTrack[2].x, uDamping = uTrack[2].y, uRadial = uTrack[2].z, uTangential = uTrack[2].w;
    vec2 uLifetime = uTrack[3].xy, uSpeed = uTrack[3].zw;
    vec2 uSizeMin = uTrack[4].xy, uSizeMax = uTrack[4].zw;
    vec2 uRotation = uTrack[5].xy, uAngular = uTrack[5].zw;
    vec2 uExtent = uTrack[6].xy, uGravity = uTrack[6].zw;
    vec4 uColourMin = uTrack[7], uColourMax = uTrack[8];
    bool aligned = uTrack[9].y > 0.5;
    float id = corner;
    s0=a0; s1=a1; s2=a2; s3=a3; s4=a4; s5=a5;
    if (uReset > 0.5) {
        s0=vec4(0.0); s1=vec4(-1.0,1.0,0.0,0.0);
        s2=vec4(0.0); s3=vec4(0.0); s4=vec4(0.0); s5=vec4(1.0,0.0,0.0,1.0);
    } else {
        float birthIndex = mod(id - uBirthStart + uCapacity, uCapacity);
#ifdef LUDORK_CHILD_UPDATE
        vec2 origin;
        float generation;
        bool born = parentEvent(birthIndex < uBirthCount, origin, generation);
        if (born) {
#else
        bool born = birthIndex < uBirthCount;
        bool recycle = uResident > 0.5 && uLoop > 0.5 && uDraining < 0.5 && s1.x >= 0.0 && s1.x + uDelta >= s1.y;
        if (born || recycle) {
            float generation = born ? mod(uSeed + floor(id / LUDORK_EMITTER_SEED_MODULUS), LUDORK_EMITTER_SEED_MODULUS) : mod(s4.w + 1.0, LUDORK_EMITTER_SEED_MODULUS);
            vec2 origin = uWorld > 0.5 ? uHost[3].xy : vec2(0.0);
#endif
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
            vec2 heading = vec2(cos(angle),sin(angle));
            vec2 velocity = heading * mix(uSpeed.x,uSpeed.y,r6);
            s5=vec4(1.0,0.0,0.0,1.0);
            if (uWorld > 0.5) {
#ifdef LUDORK_CHILD_UPDATE
                p = (uHost*vec4(p,0.0,0.0)).xy;
#else
                p = (uHost*vec4(p,0.0,1.0)).xy;
                if (born) p -= uMotion * (1.0 - (birthIndex + 0.5) / max(uBirthCount,1.0));
#endif
                velocity = (uHost*vec4(velocity,0.0,0.0)).xy;
                s5 = vec4(uHost[0].xy,uHost[1].xy);
            }
#ifdef LUDORK_CHILD_UPDATE
            p += origin;
#endif
            s0=vec4(p,velocity);
            s1=vec4(0.0,mix(uLifetime.x,uLifetime.y,r7),
                    mix(uRotation.x,uRotation.y,r8)*DEGREES_TO_RADIANS,
                    mix(uAngular.x,uAngular.y,r9)*DEGREES_TO_RADIANS);
            if (aligned) {
                vec2 direction = mat2(s5.xy,s5.zw) * heading;
                float magnitude = length(direction);
                s1.zw = magnitude > MINIMUM_RADIAL_DISTANCE ? direction / magnitude : heading;
            }
            s2=vec4(mix(uSizeMin,uSizeMax,vec2(r10,r11)),r12,0.0);
            s3=mix(uColourMin,uColourMax,vec4(r13,r14,r15,r16));
            s4=vec4(origin,randomValue(seed),generation);
        }
        if (s1.x >= 0.0) {
            float dt = uDelta;
#ifdef LUDORK_CHILD_UPDATE
            if (born) dt = 0.0;
#else
            if (born) dt *= 1.0 - (birthIndex + 0.5) / max(uBirthCount,1.0);
#endif
            float previousAge = s1.x;
            s1.x += dt;
            if (s1.x >= s1.y && uResident > 0.5 && uLoop > 0.5 && uDraining < 0.5) s1.x=mod(s1.x,s1.y);
            if (s1.x >= s1.y) s1.x = -1.0;
            else {
                vec2 radial = s0.xy-s4.xy;
                float distance = length(radial);
                radial = distance > MINIMUM_RADIAL_DISTANCE ? radial/distance : vec2(0.0);
                float age = s1.x/s1.y;
                vec2 acceleration = uGravity + radial*uRadial + vec2(-radial.y,radial.x)*uTangential;
                vec2 displacement = vec2(0.0);
                if (uTrack[9].x > 0.0) applyFields(acceleration,displacement,previousAge);
                s0.zw += acceleration*dt;
                if (uTrack[9].z > 0.5) uDamping += max(0.0,sampleCurves(age,3.0).x);
                s0.zw *= exp(-uDamping*dt);
                vec2 velocity = s0.zw * sampleCurves(age,0.0).x;
                s0.xy += velocity * dt + displacement;
                if (aligned) {
                    if (dt > 0.0) velocity += displacement / dt;
                    s2.w = length(velocity);
                    if (s2.w > MINIMUM_RADIAL_DISTANCE) s1.zw = velocity / s2.w;
                } else {
                    s1.z += s1.w * dt;
                }
            }
        }
    }
}
