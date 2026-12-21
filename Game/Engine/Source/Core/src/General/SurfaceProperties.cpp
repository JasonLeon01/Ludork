#include <General/SurfaceProperties.hpp>
#include <LudorkGenerated/UiLimits.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace {

namespace limits = ludork::engine::ui_limits;

struct Field {
    limits::Range range;
    float SurfaceProperties::* member;
};

constexpr std::array fields{
    Field{limits::hue, &SurfaceProperties::hue},
    Field{limits::opacity, &SurfaceProperties::opacity},
    Field{limits::lightBlock, &SurfaceProperties::lightBlock},
    Field{limits::lightingWeight, &SurfaceProperties::lightingWeight}};

}  // namespace

float SurfaceProperties::getHue() const {
    return hue;
}

void SurfaceProperties::setHue(float value) {
    set(&SurfaceProperties::hue, value);
}

float SurfaceProperties::getOpacity() const {
    return opacity;
}

void SurfaceProperties::setOpacity(float value) {
    set(&SurfaceProperties::opacity, value);
}

float SurfaceProperties::getLightBlock() const {
    return lightBlock;
}

void SurfaceProperties::setLightBlock(float value) {
    set(&SurfaceProperties::lightBlock, value);
}

float SurfaceProperties::getLightingWeight() const {
    return lightingWeight;
}

void SurfaceProperties::setLightingWeight(float value) {
    set(&SurfaceProperties::lightingWeight, value);
}

void SurfaceProperties::validate() const {
    for (const Field& field : fields) {
        const float value = this->*field.member;
        if (!std::isfinite(value) || value < field.range.minimum ||
            value > field.range.maximum) {
            throw std::invalid_argument(
                std::string("Surface property outside range: ") +
                field.range.name.data());
        }
    }
}

void SurfaceProperties::set(float SurfaceProperties::* member, float value) {
    SurfaceProperties next = *this;
    next.*member = value;
    next.validate();
    *this = next;
}

std::shared_ptr<SurfaceProperties> SurfaceProperties::copy() const {
    return std::make_shared<SurfaceProperties>(*this);
}

RuntimeData::Map SurfaceProperties::asDict() const {
    validate();
    RuntimeData::Map values;
    constexpr SurfaceProperties defaults;
    const ludork::runtime::StructuredArchive::Writer writer(
        values, "SurfaceProperties");
    for (const Field& field : fields) {
        writer.defaulted(field.range.name.data(), this->*field.member,
                         defaults.*field.member);
    }
    return values;
}

SurfaceProperties SurfaceProperties::fromData(const RuntimeData::Map& data) {
    SurfaceProperties result;
    for (const auto& [name, value] : data) {
        const auto field =
            std::find_if(fields.begin(), fields.end(),
                         [&fieldName = name](const Field& candidate) {
                             return fieldName == candidate.range.name;
                         });
        if (field == fields.end()) {
            throw std::invalid_argument("Unknown surface property: " + name);
        }
        result.*field->member =
            ludork::runtime::StructuredArchive::read<float>(value, name);
    }
    result.validate();
    return result;
}
