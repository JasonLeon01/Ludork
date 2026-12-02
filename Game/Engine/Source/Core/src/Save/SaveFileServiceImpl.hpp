#pragma once

#include <Save/SavePreviewState.hpp>

#include <SFML/Graphics/Image.hpp>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <BackgroundTask.hpp>
#include <unordered_map>

namespace ludork::engine {

class SaveFileServiceImpl {
public:
    struct Preview {
        std::string state = SavePreviewState::IDLE;
        double modificationTime = 0;
        std::shared_ptr<sf::Image> image;
        std::string error;
    };

    SaveFileServiceImpl();
    ~SaveFileServiceImpl();
    void enqueuePreview(std::function<void()> work);
    void enqueueWrite(std::function<void()> work);
    void waitForWrites();
    Preview read(const std::string& path, unsigned int width,
                 unsigned int height);
    void invalidate(const std::string& path);

private:
    static constexpr std::size_t CacheCapacity = 8;

    struct CacheEntry {
        std::string path;
        std::filesystem::file_time_type modified;
        std::uintmax_t size;
        unsigned int width;
        unsigned int height;
        Preview preview;
    };

    struct Work {
        std::function<void()> execute;
        bool write;
    };

    void enqueue(Work work);
    void run();
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    std::size_t pendingWrites_ = 0;
    std::deque<Work> work_;
    std::list<CacheEntry> cache_;
    std::unordered_map<std::string, std::uint64_t> revisions_;
    ludork::standard::BackgroundTask thread_;
};

SaveFileServiceImpl& saveFileService();
void waitForSaveWrites();
void shutdownSaveFiles() noexcept;

}  // namespace ludork::engine
