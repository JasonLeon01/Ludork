#pragma once

#include "FileBatch.hpp"

#include <atomic>
#include <BackgroundTask.hpp>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ludork::standard {

struct ManifestEntry {
    std::size_t index = 0;
    std::string category;
    std::filesystem::path path;
    std::string relativePath;
    std::uintmax_t fileSize = 0;
    bool dataFile = false;
    bool parseData = false;
    bool encryptedData = false;
    std::string dataLayout;
};

class FileBatchJob {
public:
    explicit FileBatchJob(std::vector<FileBatchSpec> batchSpecs,
                          std::size_t capacity,
                          FileBatchDataParser batchDataParser,
                          FileBatchDataBegin batchDataBegin,
                          FileBatchDataStep batchDataStep,
                          FileBatchDataClear batchDataClear)
        : specs(std::move(batchSpecs)),
          resultCapacity(capacity),
          dataParser(std::move(batchDataParser)),
          dataBegin(std::move(batchDataBegin)),
          dataStep(std::move(batchDataStep)),
          dataClear(std::move(batchDataClear)) {}

    std::mutex mutex;
    BackgroundTask::Condition resultReady;
    std::vector<FileBatchSpec> specs;
    std::deque<ManifestEntry> unread;
    using Results = std::map<std::size_t, FileBatchItem>;
    std::unique_ptr<Results> results = std::make_unique<Results>();
    std::optional<FileBatchError> error;
    std::atomic_bool cancellationRequested = false;
    FileBatchState state = FileBatchState::Scanning;
    std::size_t resultCapacity = 0;
    std::size_t total = 0;
    std::size_t completed = 0;
    std::size_t delivered = 0;
    std::size_t nextDeliveryIndex = 1;
    std::size_t pendingWork = 0;
    FileBatchDataParser dataParser;
    FileBatchDataBegin dataBegin;
    FileBatchDataStep dataStep;
    FileBatchDataClear dataClear;
};

class FileBatchDataConversionState {
public:
    std::mutex mutex;
    std::weak_ptr<FileBatchJob> job;
    FileBatchDataConversion conversion;
    FileBatchDataStep step;
    FileBatchDataClear clear;
    bool completed = false;
    bool cleared = false;
};

enum class WorkKind {
    Scan,
    Read,
};

struct ScanResult {
    std::deque<ManifestEntry> entries;
    std::optional<FileBatchError> error;
    bool cancelled = false;
};

struct ReadResult {
    std::optional<FileBatchItem> item;
    std::optional<FileBatchError> error;
    bool cancelled = false;
};

ScanResult scanManifest(const std::shared_ptr<FileBatchJob>& job);

ReadResult readFile(const std::shared_ptr<FileBatchJob>& job,
                    const ManifestEntry& entry);

}  // namespace ludork::standard
