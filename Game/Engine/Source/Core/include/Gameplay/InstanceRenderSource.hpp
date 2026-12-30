#pragma once

#include <Cast.hpp>

#include <memory>

class InstancedSpriteBatch;

class InstanceRenderSource {
public:
    LUDORK_CAST_ROOT(InstanceRenderSource)

    virtual ~InstanceRenderSource() = default;
    virtual std::shared_ptr<InstancedSpriteBatch> drawableBatch() = 0;
    virtual void release() noexcept = 0;
};
