#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>
#include <string>

namespace ludork::runtime::graphics {

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_RUNTIME_API EmitterSubEmitter {
    BIND_ENUM(name = "EmitterEvent")
    enum class Event : int {
        Birth = 0,
        Death = 1
    };

    BIND_PROPERTY()
    std::string sourceTrack;

    BIND_PROPERTY()
    Event event = Event::Birth;

    BIND_PROPERTY()
    int count = 1;
};

}  // namespace ludork::runtime::graphics
