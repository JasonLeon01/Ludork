#include <General/SurfaceProperties.hpp>
#include <Runtime/RuntimeDataReader.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace {

struct Field {
    const char* name;
    float SurfaceProperties::* member;
    float minimum;
    float maximum;
};

constexpr std::array fields{
    Field{"hue", &SurfaceProperties::hue, -360.0f, 360.0f},
    Field{"opacity", &SurfaceProperties::opacity, 0.0f, 1.0f},
    Field{"lightBlock", &SurfaceProperties::lightBlock, 0.0f, 1.0f},
    Field{"lightingWeight", &SurfaceProperties::lightingWeight, 0.0f, 1.0f}};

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
        if (!std::isfinite(value) || value < field.minimum ||
            value > field.maximum) {
            throw std::invalid_argument(
                std::string("Surface property outside range: ") + field.name);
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
    for (const Field& field : fields) {
        if (this->*field.member != defaults.*field.member) {
            values.emplace(
                field.name,
                RuntimeData(static_cast<double>(this->*field.member)));
        }
    }
    return values;
}

SurfaceProperties SurfaceProperties::fromData(const RuntimeData::Map& data) {
    SurfaceProperties result;
    for (const auto& [name, value] : data) {
        const auto field = std::find_if(fields.begin(), fields.end(),
                                        [&name](const Field& candidate) {
                                            return name == candidate.name;
                                        });
        if (field == fields.end()) {
            throw std::invalid_argument("Unknown surface property: " + name);
        }
        result.*field->member =
            ludork::runtime::value_reader::requireFloat(value, name);
    }
    result.validate();
    return result;
}
