#pragma once

#include <Save/SavePreviewState.hpp>

#include <SFML/Graphics/Image.hpp>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <exception>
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
    using Failure = std::function<void(std::exception_ptr)>;
    void initialize();
    void shutdown();
    void enqueuePreview(std::function<void()> work, Failure failed = {});
    void enqueueOrdered(std::function<void()> work, Failure failed);
    void runOrderedAndWait(std::function<void()> work);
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
        Failure failed;
        std::uint64_t after = 0;
    };

    struct Queue {
        std::deque<Work> work;
        std::condition_variable ready;
        ludork::standard::BackgroundTask worker;
    };

    void enqueue(Queue& queue, Work work);
    void run(Queue& queue);
    static void fail(Work& work, std::exception_ptr error) noexcept;
    std::mutex lifecycleMutex_;
    std::mutex mutex_;
    bool stopping_ = false;
    std::uint64_t submitted_ = 0;
    std::uint64_t finished_ = 0;
    Queue ordered_;
    Queue previews_;
    std::list<CacheEntry> cache_;
    std::unordered_map<std::string, std::uint64_t> revisions_;
};

SaveFileServiceImpl& saveFileService();

}  // namespace ludork::engine
