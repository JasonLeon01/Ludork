#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

/// Background save metadata and thumbnail reader. Call public methods on the
/// game thread.
BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API SavePreviewReader {
public:
    BIND_INIT()
    SavePreviewReader();
    ~SavePreviewReader();
    SavePreviewReader(const SavePreviewReader&) = delete;
    SavePreviewReader& operator=(const SavePreviewReader&) = delete;

    /// Starts a scan; the latest slot is a one-based index into paths, or zero.
    BIND_METHOD(metadata = false)
    void requestScan(const std::vector<std::string>& paths);
    BIND_METHOD(metadata = false)
    bool pollScan();
    /// Scan numbered slots without building the full path list on the caller.
    BIND_METHOD(name = "requestScan", metadata = false)
    void requestSlotScan(const std::string& prefix,
                         const std::string& extension, int count);
    BIND_METHOD(metadata = false)
    void waitScan();
    BIND_METHOD(metadata = false)
    int getNextSlot() const;
    BIND_METHOD(metadata = false)
    int getLatestSlot() const;
    BIND_METHOD(metadata = false)
    std::string getScanError() const;

    /// Starts a new preview and supersedes the previous request. Maximum size
    /// is 1024x1024.
    BIND_METHOD(metadata = false)
    void requestPreview(const std::string& path, unsigned int width,
                        unsigned int height);
    BIND_METHOD(metadata = false)
    bool pollPreview();
    /// Returns idle, loading, empty, ready or failed.
    BIND_METHOD(metadata = false)
    std::string getState() const;
    BIND_METHOD(metadata = false)
    double getModificationTime() const;
    BIND_METHOD(metadata = false)
    std::shared_ptr<sf::Image> getImage() const;
    BIND_METHOD(metadata = false)
    std::string getError() const;
    BIND_METHOD(metadata = false)
    void cancelPreview();
    /// Cancels pending results without waiting for worker I/O.
    BIND_METHOD(metadata = false)
    void cancel();
    BIND_METHOD(metadata = false)
    static void invalidate(const std::string& path);

private:
    static constexpr std::size_t MaxScanSlots = 10000;
    static constexpr unsigned int MaxPreviewDimension = 1024;

    void startScan(int count, std::function<std::string(int)> pathAt);
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
