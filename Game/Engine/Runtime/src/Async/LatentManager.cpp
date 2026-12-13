#include <Runtime/Async/LatentManager.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <RuntimeSession.hpp>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace {
struct UpdateScope {
    bool& updating;
    ~UpdateScope() {
        updating = false;
    }
};
namespace status = ludork::standard::asyncio::operation_status;
}  // namespace

const std::shared_ptr<LatentManager> latentManagerInstance =
    std::make_shared<LatentManager>();

LatentManager& latentManager() {
    return *latentManagerInstance;
}

void LatentManager::watch(std::shared_ptr<AsyncOperation> operation,
                          std::int64_t execution, RuntimeIdentityPtr notify) {
    if (!initialised_) {
        throw std::runtime_error("Engine latent runtime is not initialised");
    }
    if (!operation ||
        !ludork::runtime::reference::isFunction(RuntimeValue(notify))) {
        throw std::invalid_argument(
            "A latent operation and a callback are required");
    }
    const ludork::runtime::RuntimeScope scope;
    auto entry = std::make_shared<Entry>();
    entry->execution = execution;
    entry->operation = std::move(operation);
    entry->notify = std::move(notify);
    if (entry->operation->getStatus() == status::Completed) {
        entry->nextEvent = entry->operation->eventCount() - 1;
    }
    entries_.push_back(entry);
    const std::weak_ptr<LatentManager> manager = weak_from_this();
    const std::weak_ptr<Entry> registration = entry;
    entry->operation->onCancelled(
        [manager, registration, state = scope.state()] {
            if (!ludork::standard::ownsRuntimeSessionExecution(state)) {
                return;
            }
            const auto owner = manager.lock();
            const auto pending = registration.lock();
            if (owner && pending && pending->active) {
                owner->cancel(pending->operation);
            }
        });
}

void LatentManager::discard(std::int64_t execution) {
    std::erase_if(entries_, [execution](const auto& item) {
        if (item->execution != execution) {
            return false;
        }
        item->active = false;
        return true;
    });
}

void LatentManager::update() {
    if (updating_) {
        return;
    }
    updating_ = true;
    const UpdateScope reset{updating_};
    AsyncOperation::updateAll();
    if (entries_.empty()) {
        return;
    }
    const ludork::runtime::RuntimeScope scope;
    const auto snapshot = entries_;
    for (const auto& entry : snapshot) {
        if (!entry->active) {
            continue;
        }
        const auto& operation = entry->operation;
        const std::size_t count = operation->eventCount();
        try {
            while (entry->active && entry->nextEvent < count &&
                   operation->getStatus() != status::Cancelled) {
                const auto value = operation->tryReadEvent(entry->nextEvent);
                if (!value) {
                    break;
                }
                ++entry->nextEvent;
                static_cast<void>(ludork::runtime::reference::invoke(
                    RuntimeHandle(entry->notify),
                    {*value, RuntimeValue(false), RuntimeValue(false)}));
            }
            if (!entry->active) {
                continue;
            }
            if (operation->getStatus() == status::Cancelled) {
                cancel(operation);
            } else if (operation->getStatus() == status::Completed &&
                       entry->nextEvent == operation->eventCount()) {
                entry->active = false;
                std::erase(entries_, entry);
                static_cast<void>(ludork::runtime::reference::invoke(
                    RuntimeHandle(entry->notify),
                    {RuntimeValue(), RuntimeValue(true), RuntimeValue(false)}));
            }
        } catch (...) {
            discard(entry->execution);
            throw;
        }
    }
}

void LatentManager::cancel(const std::shared_ptr<AsyncOperation>& operation) {
    if (!operation) {
        throw std::invalid_argument("Latent operation cannot be null");
    }
    const ludork::runtime::RuntimeScope scope;
    if (operation->isPending()) {
        operation->cancel();
    }
    if (operation->getStatus() != status::Cancelled) {
        return;
    }
    const auto snapshot = entries_;
    for (const auto& entry : snapshot) {
        if (entry->active && entry->operation == operation) {
            discard(entry->execution);
            static_cast<void>(ludork::runtime::reference::invoke(
                RuntimeHandle(entry->notify),
                {RuntimeValue(), RuntimeValue(false), RuntimeValue(true)}));
        }
    }
}

bool LatentManager::isInitialised() const noexcept {
    return initialised_;
}
void LatentManager::setInitialised(bool value) noexcept {
    initialised_ = value;
}
void LatentManager::clear() noexcept {
    for (const auto& item : entries_) {
        item->active = false;
    }
    entries_.clear();
}
