#include "RuntimeMetadataReferences.hpp"

#include "RuntimeBindingTraits.hpp"
#include "RuntimeReferenceConversion.hpp"
#include <Runtime/Detail/RuntimeServices.hpp>
#include <Runtime/RuntimeReference.hpp>
#include "RuntimeServiceInternals.hpp"
#include "Metadata/ConfigVarReferences.hpp"

#include <LudorkRuntimeBinding/DynamicValueCodec.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <LuaGlue/LuaGlue.hpp>

namespace ludork::runtime::detail {

RuntimeHandle classAttributeReferences(const RuntimeValue& owner) {
    RuntimeScope runtime;
    lua_glue::StateView lua(runtime.state());
    const auto type = binding::writeLuaValue(lua, owner).as<lua_glue::Table>();
    const auto metadata = collectRuntimeAttrMetadata(lua, type);
    return reference::intern(readRuntimeReference(metadata));
}

RuntimeValue::Map classConfigReferences(const RuntimeValue& owner) {
    RuntimeScope runtime;
    lua_glue::StateView lua(runtime.state());
    const lua_glue::Object rawOwner = binding::writeLuaValue(lua, owner);
    if (!rawOwner.is<lua_glue::Table>()) {
        return {};
    }
    const lua_glue::Table descriptor =
        runtimeClassTypeDescriptor(lua, rawOwner.as<lua_glue::Table>());
    const lua_glue::Object metadata =
        descriptor.raw_get<lua_glue::Object>("metadata");
    if (!metadata.is<lua_glue::Table>()) {
        return {};
    }
    const lua_glue::Object meta =
        metadata.as<lua_glue::Table>().raw_get<lua_glue::Object>("Meta");
    return parseConfigVarReferences(binding::readLuaValue<RuntimeValue>(meta));
}

}  // namespace ludork::runtime::detail
