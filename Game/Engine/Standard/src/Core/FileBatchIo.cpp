#include <BatchWorkerPool.hpp>
#include "FileBatchInternal.hpp"

#include <DataFile.hpp>
#include "FileRead.hpp"
#include <Utf8Path.hpp>

#include <optional>
#include <exception>
#include <utility>

namespace ludork::standard {

namespace {

#ifndef __EMSCRIPTEN__
thread_local const std::atomic_bool* currentReadCancellation = nullptr;
#endif

FileBatchError batchError(std::string operation, const ManifestEntry& entry,
                          std::string message, int code = 0) {
    return {std::move(operation), entry.category, pathToUtf8(entry.path), code,
            std::move(message)};
}

}  // namespace

#ifndef __EMSCRIPTEN__
const std::atomic_bool* fileBatchReadCancellation() noexcept {
    return currentReadCancellation;
}
#endif

ReadResult readFile(const std::shared_ptr<FileBatchJob>& job,
                    const ManifestEntry& entry) {
#ifndef __EMSCRIPTEN__
    struct ReadScope {
        const std::atomic_bool* previous;
        ~ReadScope() {
            currentReadCancellation = previous;
        }
    } readScope{
        std::exchange(currentReadCancellation, &job->cancellationRequested)};
#endif
    ReadResult result;
    const auto cancelled = [&] {
        return job->cancellationRequested.load(std::memory_order_relaxed);
    };
    if (cancelled()) {
        result.cancelled = true;
        return result;
    }

    detail::FileRead read;
    try {
        read = detail::readFile(
            entry.path, &job->cancellationRequested,
            entry.dataFile ? std::nullopt : std::optional(entry.fileSize));
    } catch (const detail::FileReadError& failure) {
        read.status = failure.status;
        read.error = failure.error;
    } catch (const std::exception& exception) {
        result.error = batchError("read", entry, exception.what());
        return result;
    }
    if (read.status == detail::FileReadStatus::Cancelled || cancelled()) {
        result.cancelled = true;
        return result;
    }
    if (read.status != detail::FileReadStatus::Complete) {
        result.error = batchError(
            read.status == detail::FileReadStatus::OpenFailed ? "open" : "read",
            entry, read.error.message(), read.error.value());
        return result;
    }

    FileBatchItem item{entry.index,
                       entry.category,
                       entry.relativePath,
                       {},
                       entry.encryptedData};
    if (entry.dataFile && entry.parseData) {
        try {
            if (!BatchWorkerPool::tryRunBackground(
                    cancelled,
                    [&] {
                        auto binary =
                            decodeBinaryPayload(read.bytes, entry.encryptedData,
                                                pathToUtf8(entry.path));
                        if (binary) {
                            read.bytes = std::move(*binary);
                        }
                        item.contentBytes = read.bytes.size();
                        item.parsedData = job->dataParser(
                            read.bytes, binary.has_value(), entry.dataLayout,
                            job->cancellationRequested);
                    }) ||
                cancelled()) {
                result.cancelled = true;
                return result;
            }
            if (!item.parsedData) {
                result.error =
                    batchError("parse", entry, "Data parser returned no data");
                return result;
            }
        } catch (const std::exception& exception) {
            result.error = batchError("parse", entry, exception.what());
            return result;
        }
    } else {
        item.content = std::move(read.bytes);
    }
    result.item = std::move(item);
    return result;
}

}  // namespace ludork::standard
