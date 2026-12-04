#pragma once

#include <EngineRuntimeApi.hpp>
#include <Runtime/RuntimeData.hpp>
#include <SFML/Graphics/Image.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/// Write JSON or binary LDC synchronously after previously submitted saves.
BIND_FUNCTION(name = "saveData")
LUDORK_ENGINE_API void saveRuntimeData(const std::string& path,
                                       const RuntimeData& value);

/// Tracks the atomic replacement of a game save. Discarding the request does
/// not cancel the write.
BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API SaveWriteRequest {
public:
    ~SaveWriteRequest();
    SaveWriteRequest(const SaveWriteRequest&) = delete;
    SaveWriteRequest& operator=(const SaveWriteRequest&) = delete;

    /// Snapshot a save table and replace its screenshot with the supplied
    /// image. Omitting the image removes the screenshot from the saved data.
    BIND_METHOD(metadata = false, nonnull_return = true, defaults = {nil})
    static std::shared_ptr<SaveWriteRequest> begin(
        const std::string& path, RuntimeData data,
        std::optional<sf::Image> image = std::nullopt);

    /// Select the first empty or oldest slot and commit as one queued
    /// operation.
    BIND_METHOD(metadata = false, nonnull_return = true, defaults = {nil})
    static std::shared_ptr<SaveWriteRequest> beginAuto(
        const std::string& prefix, const std::string& extension, int count,
        RuntimeData data, std::optional<sf::Image> image = std::nullopt);
    /// Return the one-based slot selected by a successfully committed automatic
    /// write.
    BIND_METHOD(metadata = false)
    int getSlot() const;

    /// Write a complete save table and wait for it to be committed.
    BIND_METHOD(metadata = false)
    static void write(const std::string& path, RuntimeData data);

    /// Return pending, ready or failed without waiting.
    BIND_METHOD(metadata = false)
    std::string getStatus() const;

    /// Confirm success, raising an error for a pending or failed write.
    BIND_METHOD(metadata = false)
    void getResult() const;

    /// Wait for completion and propagate any error from the write.
    BIND_METHOD(metadata = false)
    void wait() const;

    /// Wait for the write and return its PNG bytes, or nil for a missing image.
    BIND_METHOD(metadata = false)
    std::optional<std::vector<std::uint8_t>> getScreenshot() const;

private:
    SaveWriteRequest();
    static std::shared_ptr<SaveWriteRequest> submit(
        const std::string& path, RuntimeData data,
        std::optional<sf::Image> image, bool replaceScreenshot,
        const std::string& extension = {}, int count = 0);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};
