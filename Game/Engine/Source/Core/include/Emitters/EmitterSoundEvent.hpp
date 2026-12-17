#pragma once
#include <EngineRuntimeApi.hpp>
#include <LudorkRuntimeBinding/Annotations.hpp>
#include <string>

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct EmitterSoundEvent {
    BIND_PROPERTY()
    float time = 0;

    BIND_PROPERTY()
    std::string asset;
};
