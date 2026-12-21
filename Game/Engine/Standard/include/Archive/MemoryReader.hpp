#pragma once

#include <Archive/Archive.hpp>

#include <array>
#include <bit>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ludork::standard {

class MemoryReader final : public Archive {
public:
    static constexpr bool loading = true;
    using TruncationHandler = void (*)();

    explicit MemoryReader(std::span<const std::uint8_t> bytes,
                          std::string_view source = "Binary data",
                          TruncationHandler onTruncation = nullptr)
        : Archive(bytes.size()),
          bytes_(bytes),
          source_(source),
          onTruncation_(onTruncation) {}

    explicit MemoryReader(std::string_view bytes,
                          std::string_view source = "Binary data",
                          TruncationHandler onTruncation = nullptr)
        : MemoryReader({reinterpret_cast<const std::uint8_t*>(bytes.data()),
                        bytes.size()},
                       source, onTruncation) {}

    [[nodiscard]] std::size_t size() const noexcept {
        return bytes_.size();
    }

    void seek(std::size_t offset) {
        checkRange(offset, 0);
        position_ = offset;
    }

    void require(std::size_t count) const {
        checkRange(position_, count);
    }

    [[nodiscard]] std::span<const std::uint8_t> readBytes(std::size_t count) {
        require(count);
        const auto bytes = bytes_.subspan(position_, count);
        position_ += count;
        return bytes;
    }

    template <ArchiveScalar T, std::endian Order = std::endian::little>
    [[nodiscard]] T readAt(std::size_t offset) const {
        checkRange(offset, sizeof(T));
        std::array<std::uint8_t, sizeof(T)> bytes;
        std::memcpy(bytes.data(), bytes_.data() + offset, bytes.size());
        convertByteOrder<Order>(bytes);
        return std::bit_cast<T>(bytes);
    }

    template <ArchiveScalar T, std::endian Order = std::endian::little>
    [[nodiscard]] T read() {
        const T value = readAt<T, Order>(position_);
        position_ += sizeof(T);
        return value;
    }

    [[nodiscard]] std::string_view readStringView(std::size_t length) {
        if (length == 0) {
            return {};
        }
        const auto bytes = readBytes(length);
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    [[nodiscard]] std::string readString(std::size_t length) {
        return std::string(readStringView(length));
    }

    [[nodiscard]] std::string readString() {
        return readString(read<std::uint32_t>());
    }

private:
    void checkRange(std::size_t offset, std::size_t count) const {
        if (offset > size() || count > size() - offset) {
            if (onTruncation_) {
                onTruncation_();
            }
            throw std::runtime_error(source_ + " is truncated at byte " +
                                     std::to_string(offset));
        }
    }

    std::span<const std::uint8_t> bytes_;
    std::string source_;
    TruncationHandler onTruncation_;
};

}  // namespace ludork::standard
