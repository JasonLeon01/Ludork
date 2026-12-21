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

void LdPakEntryReader::loadBlock(std::size_t index,
                                 const std::atomic_bool* cancelled) {
    if (cachedBlock_ == index) {
        return;
    }
    cachedBlock_ = std::numeric_limits<std::size_t>::max();
    const LdPakEntry::Block& block = entry_.blocks.at(index);
    const std::size_t size = static_cast<std::size_t>(std::min<std::uint64_t>(
        format::BlockSize,
        entry_.size - static_cast<std::uint64_t>(index) * format::BlockSize));
    if (block.offset > static_cast<std::uint64_t>(
                           std::numeric_limits<std::streamoff>::max())) {
        throw std::runtime_error("LDPak block offset is too large: " +
                                 entry_.path);
    }
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(block.offset));
    std::vector<std::uint8_t> stored(block.storedSize);
    stream_.read(reinterpret_cast<char*>(stored.data()), block.storedSize);
    if (!stream_ || stream_.gcount() != block.storedSize) {
        throw std::runtime_error("Truncated LDPak block: " + entry_.path);
    }
    processBlock(cancelled, [&] {
        decodeBlock(index, size, std::move(stored));
    });
}

void LdPakEntryReader::decodeBlock(std::size_t index, std::size_t size,
                                   std::vector<std::uint8_t> stored) {
    const auto& block = entry_.blocks[index];
    if (block.flags == format::BlockZlibFlag) {
        buffer_.resize(size);
        const auto result = standard::decompressZlibExact(stored, buffer_);
        if (result == standard::ZlibDecodeResult::InitializationFailed) {
            throw std::runtime_error(
                "Failed to initialise LDPak decompression");
        }
        if (result != standard::ZlibDecodeResult::Success) {
            throw std::runtime_error("Invalid LDPak compressed block: " +
                                     entry_.path);
        }
    } else {
        buffer_ = std::move(stored);
    }
    if (standard::crc32Bytes(buffer_) != block.crc) {
        throw std::runtime_error("LDPak block CRC mismatch: " + entry_.path);
    }
    cachedBlock_ = index;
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
    while (size != 0) {
        loadBlock(static_cast<std::size_t>(position / format::BlockSize),
                  cancelled);
        const std::size_t offset =
            static_cast<std::size_t>(position % format::BlockSize);
        const std::size_t count = std::min(size, buffer_.size() - offset);
        processBlock(cancelled, [&] {
            std::memcpy(output, buffer_.data() + offset, count);
            if (checkedPosition == position) {
                checksum = standard::crc32Bytes({output, count}, checksum);
                checkedPosition += count;
            }
        });
        output += count;
        position += count;
        size -= count;
    }
    if (checkedPosition == entry_.size && checksum != entry_.crc) {
        throw std::runtime_error("LDPak data CRC mismatch: " + entry_.path);
    }
    checkedPosition_ = checkedPosition;
    checksum_ = checksum;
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
