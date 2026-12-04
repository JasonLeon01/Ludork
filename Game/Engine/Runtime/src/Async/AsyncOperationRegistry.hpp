#pragma once

#include <Runtime/Async/AsyncOperation.hpp>

#include <unordered_map>

struct AsyncOperation::Registry {
    using PollingList = std::vector<std::shared_ptr<AsyncOperation>>;
    struct Session {
        PollingList polling;
        std::shared_ptr<const PollingList> snapshot;
        std::unordered_map<AsyncOperation*, std::weak_ptr<AsyncOperation>>
            passive;
    };

    std::mutex mutex;
    std::unordered_map<lua_State*, Session> sessions;
};
