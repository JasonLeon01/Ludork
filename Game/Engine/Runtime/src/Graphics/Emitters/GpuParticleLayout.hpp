#pragma once

#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <cstddef>

namespace ludork::runtime::graphics::gpu_particle_layout {

inline constexpr std::array<const char*, 6> StateAttributeNames{
    "a0", "a1", "a2", "a3", "a4", "a5"};
inline constexpr std::array<const char*, StateAttributeNames.size()>
    FeedbackNames{"s0", "s1", "s2", "s3", "s4", "s5"};
inline constexpr unsigned int ComponentsPerAttribute = 4;
inline constexpr unsigned int StateAttributeCount = StateAttributeNames.size();
inline constexpr unsigned int StateFloatCount =
    StateAttributeCount * ComponentsPerAttribute;
inline constexpr std::size_t StateStrideBytes = StateFloatCount * sizeof(float);
inline constexpr std::size_t AgeOffsetBytes =
    ComponentsPerAttribute * sizeof(float);
inline constexpr unsigned int CornerAttributeIndex = StateAttributeCount;
inline constexpr char CornerAttributeName[] = "corner";
struct ParentAttribute {
    const char* name;
    unsigned int binding;
    unsigned int components;
    std::size_t offset;
};
inline constexpr std::size_t GenerationOffsetBytes =
    (4 * ComponentsPerAttribute + 3) * sizeof(float);
inline constexpr std::array<ParentAttribute, 6> ParentAttributes{{
    {"parentPreviousPosition", 2, 2, 0},
    {"parentPreviousAge", 2, 1, AgeOffsetBytes},
    {"parentPreviousGeneration", 2, 1, GenerationOffsetBytes},
    {"parentCurrentPosition", 3, 2, 0},
    {"parentCurrentAge", 3, 1, AgeOffsetBytes},
    {"parentCurrentGeneration", 3, 1, GenerationOffsetBytes},
}};
static_assert(CornerAttributeIndex + 1 + ParentAttributes.size() <= 16);
inline constexpr std::size_t FieldStart = 10;
inline constexpr std::size_t FieldStride = 2;
using TrackUniforms =
    std::array<std::array<float, 4>,
               FieldStart +
                   FieldStride * EmitterTrackParameters::MaximumForceFields>;

inline constexpr int QuadVertexCount = 6;
inline constexpr int QuadComponentsPerVertex = 2;
inline constexpr float DistortionRange = 32.f;

struct RibbonVertex {
    sf::Vector2f centre;
    sf::Vector2f normal;
    sf::Vector2f tangent;
    float age;
    float u;
    float side;
    float colourRandom;
};
static_assert(sizeof(RibbonVertex) == 10 * sizeof(float));

}  // namespace ludork::runtime::graphics::gpu_particle_layout
