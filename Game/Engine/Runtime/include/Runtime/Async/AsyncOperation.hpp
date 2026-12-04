#pragma once

#include <Runtime/RuntimeValue.hpp>
#include <AsyncOperationProtocol.hpp>
#include <mutex>
#include <optional>
#include <string_view>

struct lua_State;

BIND_CLASS()
class LUDORK_RUNTIME_API AsyncOperation : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(AsyncOperation, RuntimeObject)
    ~AsyncOperation() override;

    BIND_CLASS_PROPERTY(readonly = true, metadata = false)
    static const std::string PENDING;

    BIND_CLASS_PROPERTY(readonly = true, metadata = false)
    static const std::string COMPLETED;

    BIND_CLASS_PROPERTY(readonly = true, metadata = false)
    static const std::string CANCELLED;

    /// Create an operation; an optional poll runs once per logic frame until
    /// settlement.
    BIND_METHOD(name = "new", metadata = false, defaults = {nil},
                nonnull_return = true)
    static std::shared_ptr<AsyncOperation> create(
        std::function<void(AsyncOperation&)> poll = {});

    /// Publish an intermediate Blueprint execution value without completing the
    /// operation.
    BIND_METHOD(metadata = false)
    void emit(const RuntimeValue& value);

    /// Complete once, retaining the result for every waiter, including late
    /// waiters.
    BIND_METHOD(metadata = false, defaults = {nil})
    void complete(const RuntimeValue& result = RuntimeValue());

    /// Cancel pending waiters without completing their execution flow.
    BIND_METHOD(metadata = false)
    void cancel();

    /// Return pending, completed or cancelled.
    BIND_METHOD(metadata = false)
    std::string getStatus() const;

    /// Read the completed result; pending and cancelled operations raise an
    /// error.
    BIND_METHOD(metadata = false)
    RuntimeValue getResult() const;

    void onCancelled(std::function<void()> callback);
    bool tryComplete(const RuntimeValue& result);
    bool isPending() const noexcept;
    std::size_t eventCount() const noexcept;
    std::optional<RuntimeValue> tryReadEvent(std::size_t index) const;
    static void updateAll();
    static void clearAll(lua_State* state) noexcept;

private:
    struct Registry;
    using Poll = std::function<void(AsyncOperation&)>;
    static const std::shared_ptr<Registry>& registry();
    explicit AsyncOperation(lua_State* state,
                            std::function<void(AsyncOperation&)> poll);
    std::shared_ptr<AsyncOperation> unregister();

    lua_State* state_;
    std::weak_ptr<Registry> registry_;
    mutable std::mutex mutex_;
    std::string_view status_ =
        ludork::standard::asyncio::operation_status::Pending;
    std::shared_ptr<const Poll> poll_;
    std::vector<std::function<void()>> cancellationCallbacks_;
    std::vector<RuntimeValue> events_;
};
