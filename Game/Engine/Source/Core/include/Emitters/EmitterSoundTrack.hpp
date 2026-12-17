#pragma once
#include <EngineRuntimeApi.hpp>
#include <LudorkRuntimeBinding/Annotations.hpp>
#include <string>
#include <Emitters/EmitterSoundEvent.hpp>
#include <vector>

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct EmitterSoundTrack {
    BIND_PROPERTY()
    std::string name;

    BIND_PROPERTY()
    bool enabled = true;

    BIND_PROPERTY()
    float loopPeriod = 0;

    BIND_PROPERTY()
    std::vector<EmitterSoundEvent> events;
};
