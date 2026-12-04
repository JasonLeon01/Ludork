#include <Save/SavePreviewState.hpp>
#include <Save/SavePreviewReader.hpp>

#include "SavePreviewReaderImpl.hpp"
#include <Utf8Path.hpp>
#include <BackgroundTask.hpp>

#include <filesystem>
#include <stdexcept>

namespace {

std::string failureMessage(std::exception_ptr failure) {
    try {
        std::rethrow_exception(failure);
    } catch (const std::exception& error) {
        return error.what();
    } catch (...) {
        return "Unknown save preview error";
    }
}

}  // namespace

SavePreviewReader::SavePreviewReader() : impl_(std::make_shared<Impl>()) {}

SavePreviewReader::~SavePreviewReader() {
    cancel();
}

void SavePreviewReader::requestScan(const std::vector<std::string>& paths) {
    if (paths.size() > MaxScanSlots) {
        throw std::invalid_argument("Too many save slots");
    }
    startScan(static_cast<int>(paths.size()), [paths](int slot) {
        return paths[slot - 1];
    });
}

void SavePreviewReader::requestSlotScan(const std::string& prefix,
                                        const std::string& extension,
                                        int count) {
    startScan(count, [prefix, extension](int slot) {
        return prefix + std::to_string(slot) + extension;
    });
}

void SavePreviewReader::startScan(int count,
                                  std::function<std::string(int)> pathAt) {
    const auto impl = impl_;
    std::uint64_t sequence;
    {
        std::lock_guard lock(impl->mutex);
        sequence = ++impl->scanSequence;
        impl->pendingScan.reset();
        impl->scanning = true;
    }
    const auto finish = [impl, sequence](Impl::Scan result) {
        {
            std::lock_guard lock(impl->mutex);
            if (impl->scanSequence != sequence) {
                return;
            }
            impl->pendingScan = std::move(result);
            impl->scanning = false;
        }
        impl->scanned.notify_all();
    };
    const auto failed = [finish](std::exception_ptr error) {
        finish({{}, failureMessage(error)});
    };
    try {
        ludork::engine::saveFileService().enqueuePreview(
            [impl, sequence, count, pathAt = std::move(pathAt), finish] {
                auto slots =
                    ludork::engine::SaveSlotScan::run(count, pathAt, [&] {
                        return impl->scanSequence != sequence;
                    });
                finish({slots, {}});
            },
            failed);
    } catch (...) {
        failed(std::current_exception());
        throw;
    }
}

void SavePreviewReader::waitScan() {
    std::unique_lock lock(impl_->mutex);
    ludork::standard::BackgroundTask::wait(impl_->scanned, lock, [this] {
        return !impl_->scanning;
    });
    if (impl_->pendingScan) {
        impl_->scan = std::move(*impl_->pendingScan);
        impl_->pendingScan.reset();
    }
}

int SavePreviewReader::getNextSlot() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->scan.slots.nextSlot();
}

bool SavePreviewReader::pollScan() {
    std::lock_guard lock(impl_->mutex);
    if (!impl_->pendingScan) {
        return false;
    }
    impl_->scan = std::move(*impl_->pendingScan);
    impl_->pendingScan.reset();
    return true;
}

int SavePreviewReader::getLatestSlot() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->scan.slots.latest;
}

std::string SavePreviewReader::getScanError() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->scan.error;
}

void SavePreviewReader::requestPreview(const std::string& path,
                                       unsigned int width,
                                       unsigned int height) {
    if (width == 0 || height == 0 || width > MaxPreviewDimension ||
        height > MaxPreviewDimension) {
        throw std::invalid_argument(
            "Save preview dimensions must be between 1 and " +
            std::to_string(MaxPreviewDimension));
    }
    const auto impl = impl_;
    std::uint64_t sequence;
    {
        std::lock_guard lock(impl->mutex);
        sequence = ++impl->previewSequence;
        impl->pendingPreview.reset();
        impl->preview.state = SavePreviewState::LOADING;
    }
    const auto finish =
        [impl, sequence](ludork::engine::SaveFileServiceImpl::Preview result) {
            std::lock_guard lock(impl->mutex);
            if (impl->previewSequence == sequence) {
                impl->pendingPreview = std::move(result);
            }
        };
    const auto failed = [finish](std::exception_ptr error) {
        ludork::engine::SaveFileServiceImpl::Preview result;
        result.state = SavePreviewState::FAILED;
        result.error = failureMessage(error);
        finish(std::move(result));
    };
    auto& service = ludork::engine::saveFileService();
    try {
        service.enqueuePreview(
            [impl, sequence, path, width, height, &service, finish] {
                if (impl->previewSequence == sequence) {
                    finish(service.read(path, width, height));
                }
            },
            failed);
    } catch (...) {
        failed(std::current_exception());
        throw;
    }
}

bool SavePreviewReader::pollPreview() {
    std::lock_guard lock(impl_->mutex);
    if (!impl_->pendingPreview) {
        return false;
    }
    impl_->preview = std::move(*impl_->pendingPreview);
    impl_->pendingPreview.reset();
    return true;
}

std::string SavePreviewReader::getState() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->preview.state;
}

double SavePreviewReader::getModificationTime() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->preview.modificationTime;
}

std::shared_ptr<sf::Image> SavePreviewReader::getImage() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->preview.image;
}

std::string SavePreviewReader::getError() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->preview.error;
}

void SavePreviewReader::cancelPreview() {
    std::lock_guard lock(impl_->mutex);
    ++impl_->previewSequence;
    impl_->pendingPreview.reset();
    impl_->preview = {};
}

void SavePreviewReader::cancel() {
    {
        std::lock_guard lock(impl_->mutex);
        ++impl_->previewSequence;
        ++impl_->scanSequence;
        impl_->pendingPreview.reset();
        impl_->preview = {};
        impl_->pendingScan.reset();
        impl_->scanning = false;
    }
    impl_->scanned.notify_all();
}

void SavePreviewReader::invalidate(const std::string& path) {
    ludork::engine::saveFileService().invalidate(path);
}
