#include <BackgroundTask.hpp>
#include <BatchWorkerPool.hpp>
#include "FileBatchInternal.hpp"

#include <DataFile.hpp>
#include <ReadOnlyFileProvider.hpp>
#include <Utf8Path.hpp>

#include <array>
#include <cerrno>
#include <fstream>
#include <utility>

namespace ludork::standard {

namespace {

constexpr std::size_t READ_CHUNK_SIZE = 64 * 1024;

#ifndef __EMSCRIPTEN__
thread_local const std::atomic_bool* currentReadCancellation = nullptr;
#endif

FileBatchError ioError(std::string operation, const ManifestEntry& entry,
                       std::error_code error) {
    if (!error) {
        error = std::make_error_code(std::errc::io_error);
    }
    return {
        std::move(operation), entry.category,  pathToUtf8(entry.path),
        error.value(),        error.message(),
    };
}

FileBatchError readError(const ManifestEntry& entry,
                         const std::string& message) {
    return {
        "read", entry.category, pathToUtf8(entry.path), 0, message,
    };
}

FileBatchError parseError(const ManifestEntry& entry,
                          const std::string& message) {
    return {
        "parse", entry.category, pathToUtf8(entry.path), 0, message,
    };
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
    if (entry.dataFile) {
        if (job->cancellationRequested.load(std::memory_order_relaxed)) {
            result.cancelled = true;
            return result;
        }
        try {
            std::string content = readFileBytes(entry.path);
            if (job->cancellationRequested.load(std::memory_order_relaxed)) {
                result.cancelled = true;
                return result;
            }
            FileBatchParsedData parsedData;
            std::size_t contentBytes = 0;
            if (entry.parseData) {
                try {
                    if (!BatchWorkerPool::tryRunBackground(
                            [&] {
                                return job->cancellationRequested.load();
                            },
                            [&] {
                                const bool binary =
                                    entry.encryptedData || isLdcData(content);
                                if (binary) {
                                    content = decodeDataPayload(
                                        content, pathToUtf8(entry.path));
                                }
                                contentBytes = content.size();
                                parsedData = job->dataParser(
                                    content, binary, entry.dataLayout,
                                    job->cancellationRequested);
                            })) {
                        result.cancelled = true;
                        return result;
                    }
                } catch (const std::exception& exception) {
                    result.error = parseError(entry, exception.what());
                    return result;
                }
                if (!parsedData) {
                    result.error =
                        parseError(entry, "Data parser returned no data");
                    return result;
                }
                std::string{}.swap(content);
            }
            if (job->cancellationRequested.load(std::memory_order_relaxed)) {
                result.cancelled = true;
                return result;
            }
            result.item = FileBatchItem{
                entry.index,        entry.category,      entry.relativePath,
                std::move(content), entry.encryptedData, std::move(parsedData),
                contentBytes,
            };
        } catch (const std::exception& exception) {
            result.error = readError(entry, exception.what());
        }
        return result;
    }

    try {
        const ReadOnlyFileStatus status = readOnlyFileStatus(entry.path);
        if (status.handled) {
            if (status.type != ReadOnlyFileType::Regular) {
                result.error = readError(entry, "File was not found");
                return result;
            }
            const std::vector<std::uint8_t> bytes =
                readOnlyFileBytes(entry.path);
            if (job->cancellationRequested.load(std::memory_order_relaxed)) {
                result.cancelled = true;
                return result;
            }
            if (bytes.size() != entry.fileSize) {
                result.error =
                    readError(entry, "File size changed while reading");
                return result;
            }
            result.item = FileBatchItem{
                entry.index,         entry.category,
                entry.relativePath,  std::string(bytes.begin(), bytes.end()),
                entry.encryptedData,
            };
            return result;
        }
    } catch (const std::exception& exception) {
        result.error = readError(entry, exception.what());
        return result;
    }

    errno = 0;
    std::ifstream input(entry.path, std::ios::binary);
    if (!input) {
        result.error = ioError(
            "open", entry,
            errno == 0 ? std::error_code{}
                       : std::error_code(errno, std::generic_category()));
        return result;
    }

    std::string content;
    if (entry.fileSize <= content.max_size()) {
        content.reserve(static_cast<std::size_t>(entry.fileSize));
    }
    std::array<char, READ_CHUNK_SIZE> buffer{};
    while (input) {
        BackgroundTask::yield();
        if (job->cancellationRequested.load(std::memory_order_relaxed)) {
            result.cancelled = true;
            return result;
        }
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize count = input.gcount();
        if (count > 0) {
            content.append(buffer.data(), static_cast<std::size_t>(count));
        }
    }
    if (input.bad()) {
        result.error = ioError("read", entry, {});
        return result;
    }
    if (static_cast<std::uintmax_t>(content.size()) != entry.fileSize) {
        result.error = ioError("read", entry, {});
        return result;
    }
    result.item = FileBatchItem{
        entry.index,        entry.category,      entry.relativePath,
        std::move(content), entry.encryptedData,
    };
    return result;
}

}  // namespace ludork::standard
