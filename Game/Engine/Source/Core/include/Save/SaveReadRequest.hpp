#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Runtime/RuntimeValue.hpp>
#include <memory>
#include <string>

/// Reads an exact save path in submission order. Poll on the game thread.
BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API SaveReadRequest {
public:
    ~SaveReadRequest();
    SaveReadRequest(const SaveReadRequest&) = delete;
    SaveReadRequest& operator=(const SaveReadRequest&) = delete;
    BIND_METHOD(metadata = false, nonnull_return = true)
    static std::shared_ptr<SaveReadRequest> begin(const std::string& path);
    /// Advance the Lua table conversion, returning true once a result or error
    /// is available.
    BIND_METHOD(metadata = false)
    bool poll();
    /// Return the loaded save table, or nil if missing. Errors propagate.
    BIND_METHOD(metadata = false)
    RuntimeValue getResult() const;
    BIND_METHOD(metadata = false)
    RuntimeValue wait();

private:
    SaveReadRequest();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
