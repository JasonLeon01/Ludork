#pragma once

#include <Runtime/RuntimeReference.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::global::net_impl {

class NetValueCodecImpl {
public:
    static constexpr std::size_t MaxDepth = 64;
    static constexpr std::size_t MaxNodes = 65536;
    static constexpr std::size_t MaxMessageBytes = 2 * 1024 * 1024;

    enum class Opcode : std::uint8_t {
        Snapshot = 1,
        Call,
        Send,
        SnapshotSuccess,
        CallSuccess,
        Error,
        Event
    };

    explicit NetValueCodecImpl(std::string_view input = {});
    static void validateName(std::string_view name);
    void writeOpcode(Opcode opcode);
    void writeName(std::string_view name);
    void encode(const RuntimeIdentityPtr& value);
    void encodeArguments(const RuntimeIdentityPtr& arguments);
    std::string finish();

    Opcode readOpcode();
    std::string readName();
    std::string readMessage();
    std::uint32_t readCount();
    RuntimeIdentityPtr decode();
    RuntimeIdentityPtr decodeArguments();
    void requireEnd() const;

private:
    enum class Tag : std::uint8_t {
        Nil,
        FalseValue,
        TrueValue,
        Integer,
        Float,
        String,
        Table
    };

    void encodeValue(const RuntimeValue& value, std::size_t depth,
                     bool key = false);
    RuntimeValue decodeValue(std::size_t depth, bool key = false);
    void consume(std::size_t depth);
    void write(std::uint64_t value, std::size_t width);
    void append(std::string_view bytes);
    std::uint64_t read(std::size_t width);
    std::string_view take(std::size_t bytes);

    std::size_t nodes_ = 0;
    std::string_view input_;
    std::string output_;
    std::vector<RuntimeIdentityPtr> active_;
};

}  // namespace ludork::global::net_impl
