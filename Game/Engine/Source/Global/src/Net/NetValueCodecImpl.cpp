#include "NetValueCodecImpl.hpp"

#include <UnicodeText.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace ludork::global::net_impl {

namespace protocol = generated::net;

namespace {
constexpr char messageLimitError[] = "Network message exceeds 2 MiB.";

[[noreturn]] void truncatedMessage() {
    throw std::invalid_argument("Truncated network message.");
}
}  // namespace

NetValueCodecImpl::NetValueCodecImpl(std::string_view input)
    : input_(input, "Network message", truncatedMessage),
      writer_(output_, protocol::MaxFrameBytes, messageLimitError) {
    if (input.size() > protocol::MaxFrameBytes) {
        throw std::invalid_argument(messageLimitError);
    }
}

void NetValueCodecImpl::validateName(std::string_view name) {
    if (name.empty() || name.size() > protocol::MaxNameBytes ||
        !std::all_of(name.begin(), name.end(), [](unsigned char byte) {
            return (byte >= 'a' && byte <= 'z') ||
                   (byte >= 'A' && byte <= 'Z') ||
                   (byte >= '0' && byte <= '9') || byte == '_' || byte == '.' ||
                   byte == '-';
        })) {
        throw std::invalid_argument("Network names require 1 to " +
                                    std::to_string(protocol::MaxNameBytes) +
                                    " ASCII letters, digits, dots, "
                                    "underscores or hyphens.");
    }
}

void NetValueCodecImpl::consume(std::size_t depth) {
    if (depth > protocol::MaxDepth || ++nodes_ > protocol::MaxNodes) {
        throw std::invalid_argument(
            "Network value exceeds its depth or node limit.");
    }
}

void NetValueCodecImpl::writeOpcode(Opcode opcode) {
    writer_.write(static_cast<std::uint8_t>(opcode));
}

void NetValueCodecImpl::writeName(std::string_view name) {
    validateName(name);
    writer_.write(static_cast<std::uint8_t>(name.size()));
    writer_.writeBytes(name);
}

std::string NetValueCodecImpl::finish() {
    return std::move(output_);
}

NetValueCodecImpl::Opcode NetValueCodecImpl::readOpcode() {
    return static_cast<Opcode>(input_.read<std::uint8_t>());
}

std::uint32_t NetValueCodecImpl::readCount() {
    return input_.read<std::uint32_t>();
}

std::string NetValueCodecImpl::readName() {
    const auto name = input_.readStringView(input_.read<std::uint8_t>());
    validateName(name);
    return std::string(name);
}

std::string NetValueCodecImpl::readMessage() {
    const auto text = input_.readStringView(readCount());
    if (text.size() > protocol::MaxErrorMessageBytes) {
        throw std::invalid_argument("Network error message is too long.");
    }
    ludork::standard::unicode::validateUtf8(text);
    return std::string(text);
}

void NetValueCodecImpl::requireEnd() const {
    if (input_.remaining() != 0) {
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
        writer_.write(static_cast<std::uint8_t>(kind));
    };
    const RuntimeValue value = ludork::runtime::reference::retain(original);
    if (value.isNil() && !key) {
        tag(Tag::Nil);
    } else if (const bool* boolean = value.getIf<bool>()) {
        tag(*boolean ? Tag::TrueValue : Tag::FalseValue);
    } else if (const auto* integer = value.getIf<std::int64_t>()) {
        tag(Tag::Integer);
        writer_.write(*integer);
    } else if (const double* number = value.getIf<double>()) {
        if (!std::isfinite(*number)) {
            throw std::invalid_argument("Network numbers must be finite.");
        }
        tag(Tag::Float);
        writer_.write(*number);
    } else if (const auto* text = value.getIf<std::string>()) {
        tag(Tag::String);
        writer_.writeString(*text);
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
        if (entries.size() > (protocol::MaxNodes - nodes_) / 2) {
            throw std::invalid_argument("Too many network table entries.");
        }
        tag(Tag::Table);
        writer_.writeCount(entries.size());
        for (const auto& [entryKey, entryValue] : entries) {
            encodeValue(entryKey, depth + 1, true);
            encodeValue(entryValue, depth + 1);
        }
        active_.pop_back();
    }
}

RuntimeValue NetValueCodecImpl::decodeValue(std::size_t depth, bool key) {
    consume(depth);
    const auto tag = static_cast<Tag>(input_.read<std::uint8_t>());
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
            return RuntimeValue(input_.read<std::int64_t>());
        case Tag::Float: {
            const double number = input_.read<double>();
            if (!std::isfinite(number)) {
                throw std::invalid_argument("Network numbers must be finite.");
            }
            return RuntimeValue(number);
        }
        case Tag::String:
            return RuntimeValue(input_.readString());
        case Tag::Table: {
            const auto count = readCount();
            if (count > (protocol::MaxNodes - nodes_) / 2 ||
                count > input_.remaining() / 2) {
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
    if (!size || *size < 0 ||
        static_cast<std::uint64_t>(*size) > protocol::MaxNodes) {
        throw std::invalid_argument(
            "Network arguments require a valid packed count.");
    }
    writer_.writeCount(static_cast<std::size_t>(*size));
    for (std::int64_t i = 1; i <= *size; ++i) {
        encodeValue(ludork::runtime::reference::rawGet(packed, i), 0);
    }
}

RuntimeIdentityPtr NetValueCodecImpl::decodeArguments() {
    const auto count = readCount();
    if (count > protocol::MaxNodes || count > input_.remaining()) {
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
