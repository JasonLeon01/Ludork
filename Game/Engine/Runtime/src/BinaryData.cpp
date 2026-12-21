#include "BinaryData.hpp"

#include <Archive/MemoryReader.hpp>
#include <Archive/MemoryWriter.hpp>
#include <Runtime/Data.hpp>
#include <LudorkGenerated/BinaryDataFormatConstants.hpp>
#include <LudorkGenerated/EncryptedPayloadConstants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

RuntimeData readValue(ludork::standard::MemoryReader& reader,
                      std::size_t depth) {
    if (depth > ludork::generated::data::MaximumDepth) {
        throw std::runtime_error(
            "Binary data exceeds the maximum nesting depth");
    }
    const auto tag = reader.read<std::uint8_t>();
    switch (tag) {
        case ludork::generated::data::NullTag:
            return RuntimeData();
        case ludork::generated::data::FalseTag:
            return RuntimeData(false);
        case ludork::generated::data::TrueTag:
            return RuntimeData(true);
        case ludork::generated::data::IntegerTag:
            return RuntimeData(reader.read<std::int64_t>());
        case ludork::generated::data::FloatTag: {
            const double value = reader.read<double>();
            if (!std::isfinite(value)) {
                throw std::runtime_error("Binary data requires finite numbers");
            }
            return RuntimeData(value);
        }
        case ludork::generated::data::StringTag:
            return RuntimeData(reader.readString());
        case ludork::generated::data::ArrayTag: {
            const std::size_t count = reader.read<std::uint32_t>();
            reader.require(count);
            RuntimeData::Array values;
            for (std::size_t index = 0; index < count; ++index) {
                values.push_back(readValue(reader, depth + 1));
            }
            return RuntimeData(std::move(values));
        }
        case ludork::generated::data::MapTag: {
            const std::size_t count = reader.read<std::uint32_t>();
            if (count > reader.remaining() / 5) {
                throw std::runtime_error(
                    "Binary data map count exceeds its payload");
            }
            RuntimeData::Map values;
            for (std::size_t index = 0; index < count; ++index) {
                std::string key = reader.readString();
                RuntimeData item = readValue(reader, depth + 1);
                if (!values.emplace(std::move(key), std::move(item)).second) {
                    throw std::runtime_error(
                        "Binary data contains a duplicate map key");
                }
            }
            return RuntimeData(std::move(values));
        }
        default:
            throw std::runtime_error("Invalid binary data tag at byte " +
                                     std::to_string(reader.tell() - 1));
    }
}

void writeValue(ludork::standard::MemoryWriter& writer,
                const RuntimeData& value, std::size_t depth) {
    if (depth > ludork::generated::data::MaximumDepth) {
        throw std::invalid_argument(
            "Binary data exceeds the maximum nesting depth");
    }
    if (value.isNil()) {
        writer.write(ludork::generated::data::NullTag);
    } else if (const bool* item = value.getIf<bool>()) {
        writer.write(*item ? ludork::generated::data::TrueTag
                           : ludork::generated::data::FalseTag);
    } else if (const std::int64_t* item = value.getIf<std::int64_t>()) {
        writer.write(ludork::generated::data::IntegerTag);
        writer.write(*item);
    } else if (const double* item = value.getIf<double>()) {
        if (!std::isfinite(*item)) {
            throw std::invalid_argument("Binary data requires finite numbers");
        }
        writer.write(ludork::generated::data::FloatTag);
        writer.write(*item);
    } else if (const std::string* item = value.getIf<std::string>()) {
        writer.write(ludork::generated::data::StringTag);
        writer.writeString(*item);
    } else if (const RuntimeData::Array* items =
                   value.getIf<RuntimeData::Array>()) {
        writer.write(ludork::generated::data::ArrayTag);
        writer.writeCount(items->size());
        for (const RuntimeData& item : *items) {
            writeValue(writer, item, depth + 1);
        }
    } else if (const RuntimeData::Map* items =
                   value.getIf<RuntimeData::Map>()) {
        writer.write(ludork::generated::data::MapTag);
        writer.writeCount(items->size());
        std::vector<const RuntimeData::Map::value_type*> ordered;
        ordered.reserve(items->size());
        for (const auto& item : *items) {
            ordered.push_back(&item);
        }
        std::sort(ordered.begin(), ordered.end(),
                  [](const auto* left, const auto* right) {
                      return std::lexicographical_compare(
                          left->first.begin(), left->first.end(),
                          right->first.begin(), right->first.end(),
                          [](unsigned char a, unsigned char b) {
                              return a < b;
                          });
                  });
        for (const auto* item : ordered) {
            writer.writeString(item->first);
            writeValue(writer, item->second, depth + 1);
        }
    }
}

}  // namespace

RuntimeData parseBinaryData(std::string_view bytes) {
    if (bytes.size() > ludork::generated::encrypted::MaximumDataSize) {
        throw std::runtime_error(
            "Binary data exceeds the maximum payload size");
    }
    ludork::standard::MemoryReader reader(bytes);
    RuntimeData result = readValue(reader, 0);
    if (reader.remaining() != 0) {
        throw std::runtime_error("Binary data contains trailing bytes");
    }
    return result;
}

std::string ludork::runtime::encodeBinaryData(const RuntimeData& value) {
    std::string output;
    ludork::standard::MemoryWriter writer(
        output, ludork::generated::encrypted::MaximumDataSize);
    writeValue(writer, value, 0);
    return output;
}
