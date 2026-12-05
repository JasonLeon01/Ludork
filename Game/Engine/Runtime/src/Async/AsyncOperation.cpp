#include "AsyncOperationRegistry.hpp"
#include <BackgroundTask.hpp>
#if LUDORK_WITH_LUA
#include <Runtime/RuntimeSession.hpp>
#endif

#include <algorithm>
#include <exception>
#include <iostream>
#include <utility>

const std::string AsyncOperation::PENDING =
    ludork::standard::asyncio::operation_status::Pending;
const std::string AsyncOperation::COMPLETED =
    ludork::standard::asyncio::operation_status::Completed;
const std::string AsyncOperation::CANCELLED =
    ludork::standard::asyncio::operation_status::Cancelled;

const std::shared_ptr<AsyncOperation::Registry>& AsyncOperation::registry() {
    static const auto registry = std::make_shared<Registry>();
    return registry;
}

AsyncOperation::AsyncOperation(lua_State* state, Poll poll)
    : state_(state),
      registry_(registry()),
      poll_(poll ? std::make_shared<const Poll>(std::move(poll)) : nullptr) {}

AsyncOperation::~AsyncOperation() {
    unregister();
}

std::shared_ptr<AsyncOperation> AsyncOperation::create(Poll poll) {
#if LUDORK_WITH_LUA
    ludork::runtime::RuntimeScope scope;
    lua_State* state = scope.state();
#else
    lua_State* state = nullptr;
#endif
    std::shared_ptr<AsyncOperation> operation(
        new AsyncOperation(state, std::move(poll)));
    const auto& table = registry();
    std::lock_guard lock(table->mutex);
    auto& session = table->sessions[state];
    if (operation->poll_) {
        session.polling.push_back(operation);
        session.snapshot.reset();
    } else {
        session.passive.emplace(operation.get(), operation);
    }
    return operation;
}

void AsyncOperation::emit(const RuntimeValue& value) {
    std::lock_guard lock(mutex_);
    if (status_ == PENDING) {
        events_.push_back(value);
    }
}

void AsyncOperation::complete(const RuntimeValue& result) {
    tryComplete(result);
}

bool AsyncOperation::tryComplete(const RuntimeValue& result) {
    std::shared_ptr<const Poll> poll;
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard lock(mutex_);
        if (status_ != PENDING) {
            return false;
        }
        events_.push_back(result);
        status_ = ludork::standard::asyncio::operation_status::Completed;
        callbacks.swap(cancellationCallbacks_);
        poll.swap(poll_);
    }
    unregister();
    return true;
}

void AsyncOperation::cancel() {
    std::shared_ptr<const Poll> poll;
    std::vector<RuntimeValue> events;
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard lock(mutex_);
        if (status_ != PENDING) {
            return;
        }
        status_ = ludork::standard::asyncio::operation_status::Cancelled;
        events.swap(events_);
        callbacks.swap(cancellationCallbacks_);
        poll.swap(poll_);
    }
    const auto owner = unregister();
    std::exception_ptr failure;
    for (const auto& callback : callbacks) {
        try {
            callback();
        } catch (...) {
            if (!failure) {
                failure = std::current_exception();
            }
        }
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

void AsyncOperation::onCancelled(std::function<void()> callback) {
    {
        std::lock_guard lock(mutex_);
        if (status_ != CANCELLED) {
            if (status_ == PENDING) {
                cancellationCallbacks_.push_back(std::move(callback));
            }
            return;
        }
    }
    callback();
}

std::shared_ptr<AsyncOperation> AsyncOperation::unregister() {
    const auto table = std::exchange(registry_, {}).lock();
    if (!table) {
        return {};
    }
    std::shared_ptr<AsyncOperation> owner;
    std::lock_guard lock(table->mutex);
    const auto found = table->sessions.find(state_);
    if (found == table->sessions.end()) {
        return {};
    }
    auto& session = found->second;
    if (!session.passive.erase(this)) {
        const auto it =
            std::find_if(session.polling.begin(), session.polling.end(),
                         [this](const auto& operation) {
                             return operation.get() == this;
                         });
        if (it != session.polling.end()) {
            owner = std::move(*it);
            session.polling.erase(it);
            session.snapshot.reset();
        }
    }
    if (session.polling.empty() && session.passive.empty()) {
        table->sessions.erase(found);
    }
    return owner;
}

std::string AsyncOperation::getStatus() const {
    std::lock_guard lock(mutex_);
    return std::string(status_);
}

RuntimeValue AsyncOperation::getResult() const {
    std::lock_guard lock(mutex_);
    if (status_ != COMPLETED) {
        throw std::logic_error(
            "AsyncOperation result requires completed status");
    }
    return events_.back();
}

bool AsyncOperation::isPending() const noexcept {
    std::lock_guard lock(mutex_);
    return status_ == PENDING;
}

std::size_t AsyncOperation::eventCount() const noexcept {
    std::lock_guard lock(mutex_);
    return events_.size();
}

std::optional<RuntimeValue> AsyncOperation::tryReadEvent(
    std::size_t index) const {
    std::lock_guard lock(mutex_);
    if (index >= events_.size()) {
        return std::nullopt;
    }
    return events_[index];
}

void AsyncOperation::updateAll() {
    ludork::standard::BackgroundTask::pollFrameTasks();
#if LUDORK_WITH_LUA
    ludork::runtime::RuntimeScope scope;
    lua_State* state = scope.state();
#else
    lua_State* state = nullptr;
#endif
    std::shared_ptr<const Registry::PollingList> snapshot;
    {
        const auto& table = registry();
        std::lock_guard lock(table->mutex);
        const auto found = table->sessions.find(state);
        if (found == table->sessions.end() || found->second.polling.empty()) {
            return;
        }
        auto& session = found->second;
        if (!session.snapshot) {
            session.snapshot =
                std::make_shared<const Registry::PollingList>(session.polling);
        }
        snapshot = session.snapshot;
    }
    for (const auto& operation : *snapshot) {
        std::shared_ptr<const Poll> poll;
        {
            std::lock_guard lock(operation->mutex_);
            poll = operation->poll_;
        }
        if (poll) {
            (*poll)(*operation);
        }
    }
}

void AsyncOperation::clearAll(lua_State* state) noexcept {
    decltype(Registry::sessions)::node_type retired;
    {
        const auto& table = registry();
        std::lock_guard lock(table->mutex);
        retired = table->sessions.extract(state);
    }
    if (retired.empty()) {
        return;
    }
    const auto& snapshot = retired.mapped();
    const auto cancelOne = [](const std::shared_ptr<AsyncOperation>&
                                  operation) {
        try {
            operation->cancel();
        } catch (const std::exception& error) {
            std::cerr << "Failed to cancel asynchronous operation: "
                      << error.what() << '\n';
        } catch (...) {
            std::cerr
                << "Failed to cancel asynchronous operation: unknown error\n";
        }
    };
    for (const auto& operation : snapshot.polling) {
        cancelOne(operation);
    }
    for (const auto& [key, weak] : snapshot.passive) {
        if (auto operation = weak.lock()) {
            cancelOne(operation);
        }
    }
}
