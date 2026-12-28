#include "LdPakEntryReader.hpp"
#include <BatchWorkerPool.hpp>
#include <Compression.hpp>
#include <FileBatchData.hpp>
#include <FileReadError.hpp>
#include <LudorkGenerated/LdPakFormatConstants.hpp>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace format = ludork::generated::ldpak;

namespace ludork::runtime::detail {

namespace {
constexpr unsigned ExtraBlockLimit = 4;
std::atomic_uint extraBlocks{0};

bool tryAcquireExtraBlock() noexcept {
    unsigned count = extraBlocks.load(std::memory_order_relaxed);
    while (count < ExtraBlockLimit) {
        if (extraBlocks.compare_exchange_weak(count, count + 1,
                                              std::memory_order_relaxed)) {
            return true;
        }
    }
    return false;
}

template <class Work>
void processBlock(const std::atomic_bool* cancelled, Work&& work) {
    if (cancelled == nullptr) {
        work();
    } else if (!standard::BatchWorkerPool::tryRunBackground(
                   [cancelled] {
                       return cancelled->load();
                   },
                   work)) {
        throw standard::detail::FileReadError(
            standard::detail::FileReadStatus::Cancelled, {},
            "File batch read cancelled");
    }
}
}  // namespace

LdPakEntryReader::LdPakEntryReader(const std::filesystem::path& source,
                                   const LdPakEntry& entry)
    : entry_(entry) {
    errno = 0;
    stream_.open(source, std::ios::binary);
    if (!stream_) {
        const auto error = errno
                               ? std::error_code(errno, std::generic_category())
                               : std::make_error_code(std::errc::io_error);
        throw standard::detail::FileReadError(
            standard::detail::FileReadStatus::OpenFailed, error,
            "Failed to open LDPak entry: " + entry.path);
    }
}

LdPakEntryReader::~LdPakEntryReader() {
    releaseExtraBlock();
}

void LdPakEntryReader::releaseExtraBlock() noexcept {
    lastEvicted_ = NoBlock;
    if (previous_) {
        previous_.reset();
        extraBlocks.fetch_sub(1, std::memory_order_relaxed);
    }
}

void LdPakEntryReader::selectBlock(std::size_t index, std::size_t size,
                                   bool seek,
                                   const std::atomic_bool* cancelled) {
    if (current_.index == index) {
        return;
    }
    if (seek && index == lastEvicted_ && !previous_ && tryAcquireExtraBlock()) {
        previous_.emplace();
    }
    lastEvicted_ = current_.index;
    CachedBlock& target = previous_ ? *previous_ : current_;
    if (target.index != index) {
        target.index = NoBlock;
        try {
            if (target.bytes.capacity() < size) {
                target.bytes = std::vector<std::uint8_t>(size);
            } else {
                target.bytes.resize(size);
            }
            readBlock(index, target.bytes, cancelled);
        } catch (...) {
            releaseExtraBlock();
            throw;
        }
        target.index = index;
    }
    if (previous_) {
        std::swap(current_, *previous_);
    }
    if (!seek) {
        releaseExtraBlock();
    }
}

void LdPakEntryReader::readBlock(std::size_t index,
                                 std::span<std::uint8_t> destination,
                                 const std::atomic_bool* cancelled) {
    const LdPakEntry::Block& block = entry_.blocks.at(index);
    if (block.offset > static_cast<std::uint64_t>(
                           std::numeric_limits<std::streamoff>::max())) {
        throw std::runtime_error("LDPak block offset is too large: " +
                                 entry_.path);
    }
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(block.offset));
    const bool compressed = block.flags == format::BlockZlibFlag;
    std::vector<std::uint8_t> stored;
    if (compressed) {
        stored.resize(block.storedSize);
    }
    auto* input = compressed ? stored.data() : destination.data();
    stream_.read(reinterpret_cast<char*>(input), block.storedSize);
    if (!stream_ || stream_.gcount() != block.storedSize) {
        throw std::runtime_error("Truncated LDPak block: " + entry_.path);
    }
    processBlock(cancelled, [&] {
        if (compressed) {
            const auto result =
                standard::decompressZlibExact(stored, destination);
            if (result == standard::ZlibDecodeResult::InitializationFailed) {
                throw std::runtime_error(
                    "Failed to initialise LDPak decompression");
            }
            if (result != standard::ZlibDecodeResult::Success) {
                throw std::runtime_error("Invalid LDPak compressed block: " +
                                         entry_.path);
            }
        }
        if (standard::crc32Bytes(destination) != block.crc) {
            throw std::runtime_error("LDPak block CRC mismatch: " +
                                     entry_.path);
        }
    });
}

void LdPakEntryReader::read(std::uint64_t position, void* data,
                            std::size_t size,
                            const std::atomic_bool* cancelled) {
    if (position > entry_.size || size > entry_.size - position ||
        (data == nullptr && size != 0)) {
        throw std::runtime_error("Invalid LDPak read range: " + entry_.path);
    }
    std::uint64_t checkedPosition = checkedPosition_;
    std::uint32_t checksum = checksum_;
    auto* output = static_cast<std::uint8_t*>(data);
    if (position == 0) {
        checkedPosition = 0;
        checksum = 0;
    }
    if (position != checkedPosition) {
        checkedPosition = std::numeric_limits<std::uint64_t>::max();
    }
    const bool complete = position == 0 && size == entry_.size;
    bool seek = position != nextPosition_;
    while (size != 0) {
        const std::size_t index =
            static_cast<std::size_t>(position / format::BlockSize);
        const std::size_t offset =
            static_cast<std::size_t>(position % format::BlockSize);
        const std::size_t blockSize =
            static_cast<std::size_t>(std::min<std::uint64_t>(
                format::BlockSize, entry_.size - (position - offset)));
        const std::size_t count = std::min(size, blockSize - offset);
        const bool direct = complete || (!seek && count == blockSize &&
                                         entry_.blocks[index].flags == 0);
        if (direct) {
            releaseExtraBlock();
            readBlock(index, {output, count}, cancelled);
        } else {
            selectBlock(index, blockSize, seek, cancelled);
        }
        processBlock(cancelled, [&] {
            if (!direct) {
                std::memcpy(output, current_.bytes.data() + offset, count);
            }
            if (checkedPosition == position) {
                checksum = standard::crc32Bytes({output, count}, checksum);
                checkedPosition += count;
            }
        });
        output += count;
        position += count;
        size -= count;
        seek = false;
    }
    if (checkedPosition == entry_.size && checksum != entry_.crc) {
        throw std::runtime_error("LDPak data CRC mismatch: " + entry_.path);
    }
    checkedPosition_ = checkedPosition;
    checksum_ = checksum;
    nextPosition_ = position;
}

std::vector<std::uint8_t> LdPakEntryReader::readAll() {
    if (entry_.size > std::numeric_limits<std::size_t>::max()) {
        throw std::runtime_error("LDPak entry is too large: " + entry_.path);
    }
    std::vector<std::uint8_t> result(static_cast<std::size_t>(entry_.size));
    read(0, result.data(), result.size(),
         standard::fileBatchReadCancellation());
    return result;
}

}  // namespace ludork::runtime::detail
