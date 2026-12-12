#include "NetValueCodecImpl.hpp"

#include <UnicodeText.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace ludork::global::net_impl {

NetValueCodecImpl::NetValueCodecImpl(std::string_view input) : input_(input) {
    if (input.size() > MaxMessageBytes) {
        throw std::invalid_argument("Network message exceeds 2 MiB.");
    }
}

void NetValueCodecImpl::validateName(std::string_view name) {
    if (name.empty() || name.size() > 128 ||
        !std::all_of(name.begin(), name.end(), [](unsigned char byte) {
            return (byte >= 'a' && byte <= 'z') ||
                   (byte >= 'A' && byte <= 'Z') ||
                   (byte >= '0' && byte <= '9') || byte == '_' || byte == '.' ||
                   byte == '-';
        })) {
        throw std::invalid_argument(
            "Network names require 1 to 128 ASCII letters, digits, dots, "
            "underscores or hyphens.");
    }
}

void NetValueCodecImpl::consume(std::size_t depth) {
    if (depth > MaxDepth || ++nodes_ > MaxNodes) {
        throw std::invalid_argument(
            "Network value exceeds its depth or node limit.");
    }
}

void NetValueCodecImpl::write(std::uint64_t value, std::size_t width) {
    if (width > MaxMessageBytes - output_.size()) {
        throw std::invalid_argument("Network message exceeds 2 MiB.");
    }
    for (std::size_t i = 0; i < width; ++i) {
        output_.push_back(static_cast<char>(value & 255));
        value >>= 8;
    }
}

void NetValueCodecImpl::append(std::string_view bytes) {
    if (bytes.size() > MaxMessageBytes - output_.size()) {
        throw std::invalid_argument("Network message exceeds 2 MiB.");
    }
    output_.append(bytes);
}

std::string_view NetValueCodecImpl::take(std::size_t count) {
    if (count > input_.size()) {
        throw std::invalid_argument("Truncated network message.");
    }
    const auto result = input_.substr(0, count);
    input_.remove_prefix(count);
    return result;
}

std::uint64_t NetValueCodecImpl::read(std::size_t width) {
    const auto data = take(width);
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        value |= static_cast<std::uint64_t>(static_cast<unsigned char>(data[i]))
                 << (i * 8);
    }
    return value;
}

void NetValueCodecImpl::writeOpcode(Opcode opcode) {
    write(static_cast<std::uint8_t>(opcode), 1);
}

void NetValueCodecImpl::writeName(std::string_view name) {
    validateName(name);
    write(name.size(), 1);
    append(name);
}

std::string NetValueCodecImpl::finish() {
    return std::move(output_);
}

NetValueCodecImpl::Opcode NetValueCodecImpl::readOpcode() {
    return static_cast<Opcode>(read(1));
}

std::uint32_t NetValueCodecImpl::readCount() {
    return static_cast<std::uint32_t>(read(4));
}

std::string NetValueCodecImpl::readName() {
    const auto name = take(static_cast<std::size_t>(read(1)));
    validateName(name);
    return std::string(name);
}

std::string NetValueCodecImpl::readMessage() {
    const auto text = take(readCount());
    if (text.size() > 16 * 1024) {
        throw std::invalid_argument("Network error message is too long.");
    }
    ludork::standard::unicode::validateUtf8(text);
    return std::string(text);
}

void NetValueCodecImpl::requireEnd() const {
    if (!input_.empty()) {
        throw std::invalid_argument("Trailing bytes in network message.");
    }
}

void NetValueCodecImpl::encode(const RuntimeIdentityPtr& value) {
    encodeValue(RuntimeValue(value), 0);
}

RuntimeIdentityPtr NetValueCodecImpl::decode() {
    return ludork::runtime::reference::intern(decodeValue(0)).identity();
}

void NetValueCodecImpl::encodeValue(const RuntimeValue& original,
                                    std::size_t depth, bool key) {
    consume(depth);
    const auto tag = [this](Tag kind) {
        write(static_cast<std::uint8_t>(kind), 1);
    };
    const RuntimeValue value = ludork::runtime::reference::retain(original);
    if (value.isNil() && !key) {
        tag(Tag::Nil);
    } else if (const bool* boolean = value.getIf<bool>()) {
        tag(*boolean ? Tag::TrueValue : Tag::FalseValue);
    } else if (const auto* integer = value.getIf<std::int64_t>()) {
        tag(Tag::Integer);
        write(std::bit_cast<std::uint64_t>(*integer), 8);
    } else if (const double* number = value.getIf<double>()) {
        if (!std::isfinite(*number)) {
            throw std::invalid_argument("Network numbers must be finite.");
        }
        tag(Tag::Float);
        write(std::bit_cast<std::uint64_t>(*number), 8);
    } else if (const auto* text = value.getIf<std::string>()) {
        tag(Tag::String);
        write(text->size(), 4);
        append(*text);
    } else {
        if (key || !ludork::runtime::reference::isTable(value)) {
            throw std::invalid_argument("Invalid network value or table key.");
        }
        const RuntimeHandle table = ludork::runtime::reference::intern(value);
        if (ludork::runtime::reference::hasMetatable(table)) {
            throw std::invalid_argument(
                "Network tables cannot have metatables.");
        }
        if (std::any_of(active_.begin(), active_.end(),
                        [&table](const RuntimeIdentityPtr& identity) {
                            return identity->equals(*table.identity());
                        })) {
            throw std::invalid_argument(
                "Network tables cannot contain cycles.");
        }
        active_.push_back(table.identity());
        const auto entries = ludork::runtime::reference::entries(table);
        if (entries.size() > (MaxNodes - nodes_) / 2) {
            throw std::invalid_argument("Too many network table entries.");
        }
        tag(Tag::Table);
        write(entries.size(), 4);
        for (const auto& [entryKey, entryValue] : entries) {
            encodeValue(entryKey, depth + 1, true);
            encodeValue(entryValue, depth + 1);
        }
        active_.pop_back();
    }
}

RuntimeValue NetValueCodecImpl::decodeValue(std::size_t depth, bool key) {
    consume(depth);
    const auto tag = static_cast<Tag>(read(1));
    if (key && (tag == Tag::Nil || tag == Tag::Table)) {
        throw std::invalid_argument("Invalid network table key.");
    }
    switch (tag) {
        case Tag::Nil:
            return {};
        case Tag::FalseValue:
            return RuntimeValue(false);
        case Tag::TrueValue:
            return RuntimeValue(true);
        case Tag::Integer:
            return RuntimeValue(std::bit_cast<std::int64_t>(read(8)));
        case Tag::Float: {
            const double number = std::bit_cast<double>(read(8));
            if (!std::isfinite(number)) {
                throw std::invalid_argument("Network numbers must be finite.");
            }
            return RuntimeValue(number);
        }
        case Tag::String:
            return RuntimeValue(std::string(take(readCount())));
        case Tag::Table: {
            const auto count = readCount();
            if (count > (MaxNodes - nodes_) / 2 || count > input_.size() / 2) {
                throw std::invalid_argument("Invalid network table length.");
            }
            const RuntimeHandle table = ludork::runtime::reference::table();
            for (std::uint32_t i = 0; i < count; ++i) {
                const RuntimeValue entryKey = decodeValue(depth + 1, true);
                const RuntimeValue entryValue = decodeValue(depth + 1);
                if (entryValue.isNil() ||
                    !ludork::runtime::reference::rawGet(table, entryKey)
                         .isNil()) {
                    throw std::invalid_argument(
                        "Network tables cannot contain nil entries or "
                        "duplicate keys.");
                }
                ludork::runtime::reference::rawSet(table, entryKey, entryValue);
            }
            return RuntimeValue(table);
        }
    }
    throw std::invalid_argument("Invalid network value tag.");
}

void NetValueCodecImpl::encodeArguments(const RuntimeIdentityPtr& arguments) {
    const RuntimeHandle packed =
        ludork::runtime::reference::requireTable(RuntimeValue(arguments));
    if (ludork::runtime::reference::hasMetatable(packed)) {
        throw std::invalid_argument(
            "Network arguments require an ordinary packed table.");
    }
    const RuntimeValue count = ludork::runtime::reference::rawGet(packed, "n");
    const auto* size = count.getIf<std::int64_t>();
    if (!size || *size < 0 || static_cast<std::uint64_t>(*size) > MaxNodes) {
        throw std::invalid_argument(
            "Network arguments require a valid packed count.");
    }
    write(static_cast<std::uint64_t>(*size), 4);
    for (std::int64_t i = 1; i <= *size; ++i) {
        encodeValue(ludork::runtime::reference::rawGet(packed, i), 0);
    }
}

RuntimeIdentityPtr NetValueCodecImpl::decodeArguments() {
    const auto count = readCount();
    if (count > MaxNodes || count > input_.size()) {
        throw std::invalid_argument("Invalid network argument count.");
    }
    const RuntimeHandle packed = ludork::runtime::reference::table();
    ludork::runtime::reference::rawSet(packed, "n",
                                       static_cast<std::int64_t>(count));
    for (std::uint32_t i = 0; i < count; ++i) {
        ludork::runtime::reference::rawSet(
            packed, static_cast<std::int64_t>(i + 1), decodeValue(0));
    }
    return packed.identity();
}

}  // namespace ludork::global::net_impl
