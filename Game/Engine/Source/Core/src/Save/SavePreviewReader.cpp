#include <Save/SavePreviewState.hpp>
#include <Save/SavePreviewReader.hpp>

#include "SavePreviewReaderImpl.hpp"
#include <Utf8Path.hpp>
#include <BackgroundTask.hpp>

#include <filesystem>
#include <stdexcept>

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
    const auto sequence = ++impl->scanSequence;
    {
        std::lock_guard lock(impl->mutex);
        impl->pendingScan.reset();
        impl->scanning = true;
    }
    ludork::engine::saveFileService().enqueuePreview(
        [impl, sequence, count, pathAt = std::move(pathAt)] {
            Impl::Scan result;
            try {
                result.slots =
                    ludork::engine::SaveSlotScan::run(count, pathAt, [&] {
                        return impl->scanSequence != sequence;
                    });
            } catch (const std::exception& error) {
                result.error = error.what();
            }
            std::lock_guard lock(impl->mutex);
            if (impl->scanSequence == sequence) {
                impl->pendingScan = std::move(result);
                impl->scanning = false;
                impl->scanned.notify_all();
            }
        });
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
    return impl_->scan.slots.latest;
}

std::string SavePreviewReader::getScanError() const {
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
    const auto sequence = ++impl->previewSequence;
    {
        std::lock_guard lock(impl->mutex);
        impl->pendingPreview.reset();
    }
    impl->preview.state = SavePreviewState::LOADING;
    auto* service = &ludork::engine::saveFileService();
    service->enqueuePreview([impl, sequence, path, width, height, service] {
        if (impl->previewSequence != sequence) {
            return;
        }
        auto result = service->read(path, width, height);
        std::lock_guard lock(impl->mutex);
        if (impl->previewSequence == sequence) {
            impl->pendingPreview = std::move(result);
        }
    });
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
    return impl_->preview.state;
}

double SavePreviewReader::getModificationTime() const {
    return impl_->preview.modificationTime;
}

std::shared_ptr<sf::Image> SavePreviewReader::getImage() const {
    return impl_->preview.image;
}

std::string SavePreviewReader::getError() const {
    return impl_->preview.error;
}

void SavePreviewReader::cancelPreview() {
    ++impl_->previewSequence;
    std::lock_guard lock(impl_->mutex);
    impl_->pendingPreview.reset();
    impl_->preview = {};
}

void SavePreviewReader::cancel() {
    cancelPreview();
    ++impl_->scanSequence;
    std::lock_guard lock(impl_->mutex);
    impl_->pendingScan.reset();
    impl_->scanning = false;
    impl_->scanned.notify_all();
}

void SavePreviewReader::invalidate(const std::string& path) {
    ludork::engine::saveFileService().invalidate(path);
}
