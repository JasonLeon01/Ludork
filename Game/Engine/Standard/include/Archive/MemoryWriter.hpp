#pragma once

#include <Archive/Archive.hpp>

#include <array>
#include <bit>
#include <cstring>
#include <functional>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::standard {

class MemoryWriter final : public Archive {
public:
    static constexpr bool loading = false;

    explicit MemoryWriter(std::span<std::uint8_t> buffer)
        : Archive(buffer.size()), buffer_(buffer) {}

    template <typename Buffer>
        requires(std::same_as<Buffer, std::string> ||
                 std::same_as<Buffer, std::vector<std::uint8_t>>)
    explicit MemoryWriter(Buffer& output, std::size_t limit,
                          std::string_view limitError = {})
        : Archive(limit), limitError_(limitError) {
        require(output.size());
        if constexpr (std::same_as<Buffer, std::string>) {
            output_ = &output;
        } else {
            vector_ = &output;
        }
        position_ = output.size();
    }

    MemoryWriter(const MemoryWriter&) = delete;
    MemoryWriter& operator=(const MemoryWriter&) = delete;

    void writeBytes(std::span<const std::uint8_t> bytes) {
        require(bytes.size());
        if (bytes.empty()) {
            return;
        }
        if (output_) {
            output_->append(reinterpret_cast<const char*>(bytes.data()),
                            bytes.size());
        } else if (vector_) {
            if (overlaps(bytes)) {
                const std::vector<std::uint8_t> copy(bytes.begin(),
                                                     bytes.end());
                vector_->insert(vector_->end(), copy.begin(), copy.end());
            } else {
                vector_->insert(vector_->end(), bytes.begin(), bytes.end());
            }
        } else {
            std::memmove(buffer_.data() + position_, bytes.data(),
                         bytes.size());
        }
        position_ += bytes.size();
    }

    template <ArchiveScalar T, std::endian Order = std::endian::little>
    void write(T value) {
        auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value);
        convertByteOrder<Order>(bytes);
        writeBytes(bytes);
    }

    void writeBytes(std::string_view bytes) {
        writeBytes(asBytes(bytes));
    }

    void writeCount(std::size_t count) {
        write(checkedCount(count));
    }

    void writeString(std::string_view value) {
        const auto count = checkedCount(value.size());
        require(value.size(), sizeof(count));
        std::string copy;
        if (!value.empty() && overlaps(asBytes(value))) {
            copy = value;
            value = copy;
        }
        write(count);
        writeBytes(value);
    }

private:
    static std::uint32_t checkedCount(std::size_t count) {
        if (count > std::numeric_limits<std::uint32_t>::max()) {
            throw std::invalid_argument("Binary data length exceeds uint32");
        }
        return static_cast<std::uint32_t>(count);
    }

    static std::span<const std::uint8_t> asBytes(std::string_view bytes) {
        return {reinterpret_cast<const std::uint8_t*>(bytes.data()),
                bytes.size()};
    }

    bool overlaps(std::span<const std::uint8_t> bytes) const {
        std::span<const std::uint8_t> destination = buffer_;
        if (output_) {
            destination = asBytes({output_->data(), output_->size() + 1});
        } else if (vector_) {
            destination = *vector_;
        }
        const std::less<const std::uint8_t*> less;
        return !destination.empty() &&
               less(bytes.data(), destination.data() + destination.size()) &&
               less(destination.data(), bytes.data() + bytes.size());
    }

    void require(std::size_t count, std::size_t prefix = 0) const {
        if ((output_ && position_ != output_->size()) ||
            (vector_ && position_ != vector_->size())) {
            throw std::logic_error("Archive output size changed while writing");
        }
        if (prefix > remaining() || count > remaining() - prefix) {
            if (!limitError_.empty()) {
                throw std::invalid_argument(limitError_);
            }
            throw std::invalid_argument(
                "Binary data exceeds the maximum payload size");
        }
    }

    std::span<std::uint8_t> buffer_;
    std::string* output_ = nullptr;
    std::vector<std::uint8_t>* vector_ = nullptr;
    std::string limitError_;
};

}  // namespace ludork::standard
