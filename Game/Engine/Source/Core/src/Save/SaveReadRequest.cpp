#include <Save/SaveReadRequest.hpp>
#include "SaveFileServiceImpl.hpp"
#include "SaveReadRequestImpl.hpp"
#include <Runtime/Data.hpp>
#include <Runtime/FileBatchDocument.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <Utf8Path.hpp>
#include <filesystem>

SaveReadRequest::SaveReadRequest() : impl_(std::make_unique<Impl>()) {}
SaveReadRequest::~SaveReadRequest() = default;

std::shared_ptr<SaveReadRequest> SaveReadRequest::begin(
    const std::string& path) {
    auto request = std::shared_ptr<SaveReadRequest>(new SaveReadRequest());
    auto file = std::filesystem::absolute(ludork::standard::pathFromUtf8(path));
    const auto weak = std::weak_ptr(request->impl_->work);
    const auto finish = [weak](ludork::standard::FileBatchParsedData document,
                               std::exception_ptr failure) {
        if (auto work = weak.lock()) {
            {
                std::lock_guard lock(work->mutex);
                work->document = std::move(document);
                work->failure = failure;
                work->finished = true;
            }
            work->wake.notify_all();
        }
    };
    ludork::engine::saveFileService().enqueueOrdered(
        [weak, finish, file = std::move(file)] {
            if (weak.expired()) {
                return;
            }
            ludork::standard::FileBatchParsedData document;
            if (std::filesystem::is_regular_file(file)) {
                auto data = ludork::runtime::loadExactData(file);
                if (!data.getIf<RuntimeData::Map>()) {
                    throw std::invalid_argument("Save data must be an object");
                }
                document = std::make_shared<ludork::runtime::FileBatchDocument>(
                    std::move(data));
            }
            finish(std::move(document), nullptr);
        },
        [finish](std::exception_ptr failure) {
            finish({}, failure);
        });
    return request;
}

bool SaveReadRequest::poll() {
    if (impl_->complete) {
        return true;
    }
    if (!impl_->conversion) {
        std::lock_guard lock(impl_->work->mutex);
        if (!impl_->work->finished) {
            return false;
        }
        if (!impl_->work->document) {
            impl_->complete = true;
            return true;
        }
        ludork::runtime::RuntimeScope scope;
        impl_->conversion = impl_->work->document->begin(scope.state());
        impl_->work->document.reset();
    }
    auto result = ludork::runtime::FileBatchDocument::stepValue(
        impl_->conversion, 4096, 2.0);
    if (result) {
        impl_->result = std::move(*result);
        auto release = impl_->conversion->clear();
        impl_->conversion.reset();
        ludork::engine::saveFileService().enqueuePreview(
            [release = std::move(release)] {});
        impl_->complete = true;
    }
    return impl_->complete;
}

RuntimeValue SaveReadRequest::getResult() const {
    if (!impl_->complete) {
        throw std::logic_error("Save read is pending");
    }
    if (impl_->work->failure) {
        std::rethrow_exception(impl_->work->failure);
    }
    return impl_->result;
}

RuntimeValue SaveReadRequest::wait() {
    {
        std::unique_lock lock(impl_->work->mutex);
        ludork::standard::BackgroundTask::wait(impl_->work->wake, lock, [this] {
            return impl_->work->finished;
        });
    }
    while (!poll()) {
        // Synchronous callers require the complete Lua table before returning.
    }
    return getResult();
}
