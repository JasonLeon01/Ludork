#pragma once

#include <Save/SavePreviewReader.hpp>
#include "SaveFileServiceImpl.hpp"
#include "SaveSlotScan.hpp"

#include <BackgroundTask.hpp>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>

struct SavePreviewReader::Impl {
    struct Scan {
        ludork::engine::SaveSlotScan slots;
        std::string error;
    };

    std::atomic<std::uint64_t> scanSequence{0};
    std::atomic<std::uint64_t> previewSequence{0};
    std::mutex mutex;
    ludork::standard::BackgroundTask::Condition scanned;
    bool scanning = false;
    std::optional<Scan> pendingScan;
    std::optional<ludork::engine::SaveFileServiceImpl::Preview> pendingPreview;
    Scan scan;
    ludork::engine::SaveFileServiceImpl::Preview preview;
};
