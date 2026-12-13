#pragma once

#include <CoreMinimal.hpp>

#include <RuntimeApi.hpp>
#include <Runtime/RuntimeIdentity.hpp>
#include <cstdint>
#include <vector>
#include <Runtime/Async/AsyncOperation.hpp>

BIND_CLASS(metadata = false, bind_bases = false)
class LUDORK_RUNTIME_API LatentManager
    : public std::enable_shared_from_this<LatentManager> {
public:
    BIND_INIT()
    LatentManager() = default;

    BIND_METHOD(metadata = false)
    void watch(std::shared_ptr<AsyncOperation> operation,
               std::int64_t execution, RuntimeIdentityPtr notify);

    BIND_METHOD(metadata = false)
    void discard(std::int64_t execution);

    BIND_METHOD(metadata = false)
    void update();

    BIND_METHOD(metadata = false)
    void cancel(const std::shared_ptr<AsyncOperation>& operation);

    bool isInitialised() const noexcept;
    void setInitialised(bool value) noexcept;
    void clear() noexcept;

private:
    struct Entry {
        std::shared_ptr<AsyncOperation> operation;
        std::size_t nextEvent = 0;
        std::int64_t execution;
        RuntimeIdentityPtr notify;
        bool active = true;
    };

    std::vector<std::shared_ptr<Entry>> entries_;
    bool initialised_ = false;
    bool updating_ = false;
};

LUDORK_RUNTIME_API LatentManager& latentManager();

BIND_MODULE_PROPERTY(name = "latentManager", readonly = true, cache = true,
                     metadata = false)
extern LUDORK_RUNTIME_API const std::shared_ptr<LatentManager>
    latentManagerInstance;
