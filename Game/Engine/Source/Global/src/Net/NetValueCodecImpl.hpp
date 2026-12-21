#pragma once

#include <Archive/MemoryReader.hpp>
#include <Archive/MemoryWriter.hpp>
#include <LudorkGenerated/NetProtocolConstants.hpp>
#include <Runtime/RuntimeReference.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::global::net_impl {

class NetValueCodecImpl {
public:
    using Opcode = generated::net::Opcode;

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
    using Tag = generated::net::Tag;

    void encodeValue(const RuntimeValue& value, std::size_t depth,
                     bool key = false);
    RuntimeValue decodeValue(std::size_t depth, bool key = false);
    void consume(std::size_t depth);
    std::size_t nodes_ = 0;
    standard::MemoryReader input_;
    std::string output_;
    standard::MemoryWriter writer_;
    std::vector<RuntimeIdentityPtr> active_;
};

}  // namespace ludork::global::net_impl
