#include <Compression.hpp>

#include <zlib.h>

#include <array>
#include <limits>
#include <stdexcept>

namespace ludork::standard {
namespace {
constexpr std::size_t DecompressionChunkSize = 32 * 1024;
static_assert(BestZlibCompression == Z_BEST_COMPRESSION);
static_assert(DetectZlibOrGzipWindowBits == MAX_WBITS + 32);
}  // namespace

std::vector<std::uint8_t> compressZlib(std::span<const std::uint8_t> bytes,
                                       int level) {
    if (bytes.size() > std::numeric_limits<uLong>::max()) {
        throw std::runtime_error("Zlib input is too large");
    }
    uLongf resultSize = compressBound(static_cast<uLong>(bytes.size()));
    std::vector<std::uint8_t> result(resultSize);
    const int status = compress2(result.data(), &resultSize, bytes.data(),
                                 static_cast<uLong>(bytes.size()), level);
    if (status != Z_OK) {
        throw std::runtime_error("Failed to compress zlib data");
    }
    result.resize(resultSize);
    return result;
}

std::vector<std::uint8_t> decompressZlib(std::span<const std::uint8_t> bytes,
                                         int windowBits) {
    if (bytes.size() > std::numeric_limits<uInt>::max()) {
        throw std::runtime_error("Zlib input is too large");
    }
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(bytes.data());
    stream.avail_in = static_cast<uInt>(bytes.size());
    if (inflateInit2(&stream, windowBits) != Z_OK) {
        throw std::runtime_error("Failed to initialise zlib decompression");
    }
    std::vector<std::uint8_t> result;
    std::array<std::uint8_t, DecompressionChunkSize> buffer{};
    int status = Z_OK;
    while (status == Z_OK) {
        stream.next_out = buffer.data();
        stream.avail_out = static_cast<uInt>(buffer.size());
        status = inflate(&stream, Z_NO_FLUSH);
        const std::size_t produced = buffer.size() - stream.avail_out;
        result.insert(result.end(), buffer.begin(), buffer.begin() + produced);
    }
    inflateEnd(&stream);
    if (status != Z_STREAM_END) {
        throw std::runtime_error("Failed to decompress zlib data");
    }
    return result;
}

ZlibDecodeResult decompressZlibExact(
    std::span<const std::uint8_t> bytes,
    std::span<std::uint8_t> destination) noexcept {
    if (bytes.size() > std::numeric_limits<uLong>::max() ||
        destination.size() > std::numeric_limits<uLongf>::max()) {
        return ZlibDecodeResult::TooLarge;
    }

    // uncompress2 does not report bytes produced when the output limit is zero.
    std::uint8_t emptyProbe{};
    uLongf produced =
        destination.empty() ? 1 : static_cast<uLongf>(destination.size());
    uLong consumed = static_cast<uLong>(bytes.size());
    const int status =
        uncompress2(destination.empty() ? &emptyProbe : destination.data(),
                    &produced, bytes.data(), &consumed);
    if (status == Z_MEM_ERROR || status == Z_VERSION_ERROR) {
        return ZlibDecodeResult::InitializationFailed;
    }
    if (status != Z_OK || consumed != bytes.size() ||
        produced != destination.size()) {
        return ZlibDecodeResult::InvalidData;
    }
    return ZlibDecodeResult::Success;
}

std::uint32_t crc32Bytes(std::span<const std::uint8_t> bytes,
                         std::uint32_t seed) noexcept {
    if (bytes.empty()) {
        return seed;
    }
    return static_cast<std::uint32_t>(
        crc32_z(seed, bytes.data(), bytes.size()));
}

}  // namespace ludork::standard
