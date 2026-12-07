#define IN in
#define OUT out
#define TEX texture
#define LUDORK_EMITTER_CURVE_SAMPLES LUDORK_SAMPLE_COUNT.0
#define LUDORK_EMITTER_CURVE_ROWS LUDORK_ROW_COUNT.0
#define LUDORK_EMITTER_SEED_MODULUS LUDORK_SEED_MODULUS.0
#define LUDORK_EMITTER_SHAPE_LINE LUDORK_SHAPE_LINE.0
#define LUDORK_EMITTER_SHAPE_RECTANGLE LUDORK_SHAPE_RECTANGLE.0
#define LUDORK_EMITTER_SHAPE_DISK LUDORK_SHAPE_DISK.0
#define LUDORK_EMITTER_SHAPE_RING LUDORK_SHAPE_RING.0
// LUDORK_ATTRIBUTES
const float DEGREES_TO_RADIANS = 0.01745329252;
uniform sampler2D uCurves;
vec4 sampleCurves(float age, float rowIndex) {
    float lastSample = LUDORK_EMITTER_CURVE_SAMPLES - 1.0;
    float row = (rowIndex + 0.5) / LUDORK_EMITTER_CURVE_ROWS;
    float x = clamp(age, 0.0, 1.0) * lastSample;
    float left = floor(x);
    return mix(TEX(uCurves, vec2((left + 0.5) / LUDORK_EMITTER_CURVE_SAMPLES, row)),
               TEX(uCurves, vec2((min(left + 1.0, lastSample) + 0.5) / LUDORK_EMITTER_CURVE_SAMPLES, row)), fract(x));
}
