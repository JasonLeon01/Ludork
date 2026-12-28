#pragma once

#include "LdPakEntry.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace ludork::runtime::detail {

class LdPakEntryReader final {
public:
    LdPakEntryReader(const std::filesystem::path& source,
                     const LdPakEntry& entry);
    ~LdPakEntryReader();
    void read(std::uint64_t position, void* data, std::size_t size,
              const std::atomic_bool* cancelled = nullptr);
    [[nodiscard]] std::vector<std::uint8_t> readAll();

private:
    static constexpr std::size_t NoBlock =
        std::numeric_limits<std::size_t>::max();

    struct CachedBlock {
        std::size_t index = NoBlock;
        std::vector<std::uint8_t> bytes;
    };

    void readBlock(std::size_t index, std::span<std::uint8_t> destination,
                   const std::atomic_bool* cancelled);
    void selectBlock(std::size_t index, std::size_t size, bool seek,
                     const std::atomic_bool* cancelled);
    void releaseExtraBlock() noexcept;

    const LdPakEntry& entry_;
    std::ifstream stream_;
    CachedBlock current_;
    std::optional<CachedBlock> previous_;
    std::size_t lastEvicted_ = NoBlock;
    std::uint64_t nextPosition_ = 0;
    std::uint64_t checkedPosition_ = 0;
    std::uint32_t checksum_ = 0;
};

}  // namespace ludork::runtime::detail
