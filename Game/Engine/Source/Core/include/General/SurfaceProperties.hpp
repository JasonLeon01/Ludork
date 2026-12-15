#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Runtime/RuntimeData.hpp>

#include <memory>

BIND_CLASS(table_init = true, strict_fields = true)
struct LUDORK_ENGINE_API SurfaceProperties {
    float hue = 0.0f;
    float opacity = 1.0f;
    float lightBlock = 0.0f;
    float lightingWeight = 1.0f;

    BIND_METHOD(property = "hue", setter = "setHue", default = 0.0)
    float getHue() const;
    void setHue(float value);

    BIND_METHOD(property = "opacity", setter = "setOpacity", default = 1.0)
    float getOpacity() const;
    void setOpacity(float value);

    BIND_METHOD(property = "lightBlock", setter = "setLightBlock",
                default = 0.0)
    float getLightBlock() const;
    void setLightBlock(float value);

    BIND_METHOD(property = "lightingWeight", setter = "setLightingWeight",
                default = 1.0)
    float getLightingWeight() const;
    void setLightingWeight(float value);

    bool operator==(const SurfaceProperties&) const = default;
    void validate() const;
    void set(float SurfaceProperties::* member, float value);

    BIND_METHOD(Pure = true, nonnull_return = true)
    std::shared_ptr<SurfaceProperties> copy() const;

    BIND_METHOD(Pure = true)
    RuntimeData::Map asDict() const;
    static SurfaceProperties fromData(const RuntimeData::Map& data);
};
