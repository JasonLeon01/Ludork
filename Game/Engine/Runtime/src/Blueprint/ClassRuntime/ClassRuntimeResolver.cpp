#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Runtime/RuntimeProviderFacade.hpp>
#include <StringUtils.hpp>
#include <ClassRuntimeProtocol.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeReflection.hpp>
#include "ClassRuntimeInternal.hpp"
#include "BlueprintAttributeDeclarations.hpp"
#include "LuaServices/RuntimeBindingTraits.hpp"
#include "LuaServices/RuntimeReferenceConversion.hpp"
#include "LuaServices/RuntimeServiceInternals.hpp"
#include <LudorkRuntimeBinding/DynamicValueCodec.hpp>
#include <LudorkRuntimeBinding/PureDataCodec.hpp>

#include <Runtime/Components/ComponentRuntime.hpp>
#include <Runtime/RuntimeValue.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <Runtime/TypedDataService.hpp>
#include <Runtime/Data.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <new>

extern "C" {
#include <lauxlib.h>
}

namespace ludork::runtime::class_runtime_detail {

using namespace ludork::runtime::reference;

RuntimeHandle requireModuleTable(const std::string& moduleName) {
    const RuntimeValue module = requireModule(moduleName);
    if (!isTable(module)) {
        throw std::runtime_error("Lua module did not return a table: " +
                                 moduleName);
    }
    return intern(module);
}

namespace {

constexpr const char* resolverMetatable = "Ludork.Runtime.ClassRuntimeState";
constexpr std::string_view blueprintPrefix = "Data.Blueprints.";

int destroyResolver(lua_State* state) {
    auto* storage = static_cast<std::unique_ptr<ClassRuntimeState>*>(
        luaL_checkudata(state, 1, resolverMetatable));
    storage->~unique_ptr();
    return 0;
}

void indexClassPath(ClassRuntimeState& state, const std::string& classPath,
                    bool dataBacked) {
    std::string className;
    if (dataBacked) {
        className = classPath;
        std::replace(className.begin(), className.end(), '.', '_');
    } else {
        className = classPath.substr(classPath.find_last_of('.') + 1);
    }
    state.classNames.insert_or_assign(std::move(className), classPath);
}

}  // namespace

ClassRuntimeState* existingResolverState(lua_State* state) noexcept {
    lua_getfield(state, LUA_REGISTRYINDEX, CLASS_RESOLVER_STATE_KEY);
    auto* storage = static_cast<std::unique_ptr<ClassRuntimeState>*>(
        luaL_testudata(state, -1, resolverMetatable));
    ClassRuntimeState* result = storage == nullptr ? nullptr : storage->get();
    lua_pop(state, 1);
    return result;
}

ClassRuntimeState& resolverState() {
    RuntimeScope scope;
    lua_State* state = scope.state();
    if (ClassRuntimeState* existing = existingResolverState(state)) {
        return *existing;
    }
    const RuntimeHandle configReferenceCache = table(WeakMode::Keys);
    if (luaL_newmetatable(state, resolverMetatable)) {
        lua_pushcfunction(state, destroyResolver);
        lua_setfield(state, -2, "__gc");
    }
    lua_pop(state, 1);
    auto* storage = new (
        lua_newuserdatauv(state, sizeof(std::unique_ptr<ClassRuntimeState>), 0))
        std::unique_ptr<ClassRuntimeState>(
            std::make_unique<ClassRuntimeState>());
    (*storage)->configReferenceCache = configReferenceCache;
    luaL_setmetatable(state, resolverMetatable);
    lua_setfield(state, LUA_REGISTRYINDEX, CLASS_RESOLVER_STATE_KEY);
    return **storage;
}

void clearResolverState(lua_State* state) noexcept {
    lua_getfield(state, LUA_REGISTRYINDEX, CLASS_RESOLVER_STATE_KEY);
    auto* storage = static_cast<std::unique_ptr<ClassRuntimeState>*>(
        luaL_testudata(state, -1, resolverMetatable));
    if (storage != nullptr) {
        storage->reset();
    }
    lua_pop(state, 1);
    lua_pushnil(state);
    lua_setfield(state, LUA_REGISTRYINDEX, CLASS_RESOLVER_STATE_KEY);
}

std::optional<std::string> directModuleMetadataType(
    const std::string& moduleName) {
    const std::string metadataModule =
        moduleName + ludork::generated::resources::MetadataModuleSuffix;
    if (!moduleExists(metadataModule)) {
        return std::nullopt;
    }
    const RuntimeHandle metadata = requireModuleTable(metadataModule);
    std::optional<std::string> result;
    for (const auto& entry : entries(metadata)) {
        if (!is<std::string>(entry.first) || !isTable(entry.second)) {
            continue;
        }
        if (result.has_value()) {
            throw std::runtime_error(
                "Metadata module for directly returned class must contain one "
                "type: " +
                metadataModule);
        }
        result = as<std::string>(entry.first);
    }
    if (!result.has_value()) {
        throw std::runtime_error(
            "Metadata module for directly returned class contains no type: " +
            metadataModule);
    }
    return result;
}

RuntimeValue moduleClass(const RuntimeValue& rawModule,
                         const std::string& moduleName,
                         const std::string& className) {
    if (!isTable(rawModule)) {
        return RuntimeValue();
    }
    const RuntimeValue module = rawModule;
    const RuntimeValue classMarker =
        rawGet(ludork::runtime::reference::intern(module),
               ludork::standard::class_runtime::protocol::CLASS_MARKER_FIELD);
    if (is<bool>(classMarker) && as<bool>(classMarker)) {
        const std::size_t separator = moduleName.find_last_of('.');
        const std::string moduleType = separator == std::string::npos
                                           ? moduleName
                                           : moduleName.substr(separator + 1);
        if (moduleType == className) {
            return rawModule;
        }
        const std::optional<std::string> metadataType =
            directModuleMetadataType(moduleName);
        return metadataType.has_value() && *metadataType == className
                   ? rawModule
                   : RuntimeValue();
    }
    const RuntimeValue member =
        rawGet(ludork::runtime::reference::intern(module), className);
    return !member.isNil() ? member : RuntimeValue();
}

std::string normalizeClassPath(std::string_view path) {
    using ludork::standard::asciiTrim;
    const auto reference = asciiTrim(asciiTrim(path), "/\\");
    if (!reference.starts_with(blueprintPrefix)) {
        return std::string(path);
    }
    const auto key =
        asciiTrim(reference.substr(blueprintPrefix.size()), "./\\");
    std::string result(blueprintPrefix);
    result.append(key);
    std::replace_if(
        result.begin(), result.end(),
        [](char c) {
            return c == '/' || c == '\\';
        },
        '.');
    return result;
}

std::tuple<RuntimeValue, RuntimeValue> resolveClass(
    const std::string& classPath, const RuntimeValue& rawRoot) {
    ClassRuntimeState& state = resolverState();
    const auto cached = state.records.find(classPath);
    if (cached != state.records.end()) {
        return {RuntimeValue(cached->second->classType),
                cached->second->definition};
    }
    if (!state.resolving.insert(classPath).second) {
        throw std::invalid_argument("Invalid Blueprint '" + classPath +
                                    "': cyclic parent chain");
    }
    const auto finishResolution = [&classPath](ClassRuntimeState* current) {
        current->resolving.erase(classPath);
    };
    std::unique_ptr<ClassRuntimeState, decltype(finishResolution)> resolution(
        &state, finishResolution);

    const std::size_t separator = classPath.find_last_of('.');
    if (separator == std::string::npos) {
        throw std::runtime_error("Class " + classPath + " not found");
    }
    const std::string modulePath = classPath.substr(0, separator);
    const std::string className = classPath.substr(separator + 1);
    RuntimeValue rawData = RuntimeValue();
    if (!is<std::string>(rawRoot) || as<std::string>(rawRoot).empty()) {
        rawData =
            RuntimeValue(runtimeProviders().blueprintClassData(classPath));
    }
    RuntimeValue targetClass = RuntimeValue();
    if (!isTable(rawData)) {
        if (moduleExists(classPath)) {
            targetClass = moduleClass(requireModuleTable(classPath), classPath,
                                      className);
        }
        if (targetClass.isNil() && moduleExists(modulePath)) {
            targetClass = moduleClass(requireModuleTable(modulePath),
                                      modulePath, className);
        }
        if (!targetClass.isNil()) {
            auto record = std::make_shared<ClassRuntimeState::ClassRecord>();
            record->classType = intern(targetClass);
            state.records.emplace(classPath, std::move(record));
            indexClassPath(state, classPath, false);
            return {targetClass, RuntimeValue()};
        }

        std::string filePath = classPath;
        std::replace(filePath.begin(), filePath.end(), '.', '/');
        if (is<std::string>(rawRoot) && !as<std::string>(rawRoot).empty()) {
            filePath = as<std::string>(rawRoot) + "/" + filePath;
        }
        filePath += ludork::generated::resources::DataExtension;
        if (!dataExists(filePath)) {
            throw std::runtime_error("Class " + classPath + " not found");
        }
        RuntimeScope scope;
        rawData = detail::readRuntimeReference(binding::writePureDataValue(
            lua_glue::StateView(scope.state()), loadData(filePath)));
    }
    if (!isTable(rawData)) {
        throw std::runtime_error("Class data must be a table: " + classPath);
    }
    RuntimeValue definitionData = rawData;
    const RuntimeValue rawParentPath =
        rawGet(ludork::runtime::reference::intern(definitionData), "parent");
    if (!is<std::string>(rawParentPath)) {
        throw std::runtime_error("Class parent is missing: " + classPath);
    }
    const std::string parentPath =
        normalizeClassPath(as<std::string>(rawParentPath));
    const RuntimeValue parentClass =
        std::get<0>(resolveClass(parentPath, rawRoot));
    if (!isTable(parentClass)) {
        throw std::runtime_error("Class parent was not resolved: " +
                                 parentPath);
    }

    const RuntimeHandle loader = requireModuleTable("Global.Blueprint");
    const RuntimeValue loaded =
        first(invoke(intern(rawGet(loader, "LoadClass")),
                     {rawGet(intern(definitionData), "compiledContent"),
                      RuntimeValue(classPath)}));
    if (!isTable(loaded)) {
        throw std::invalid_argument("Invalid compiled Blueprint: " + classPath);
    }
    const RuntimeHandle program = intern(loaded);
    RuntimeValue classAttrs = rawGet(program, "attrs");
    const RuntimeValue parentClassTable = parentClass;
    const RuntimeValue rawParentScriptMixin = get(
        ludork::runtime::reference::intern(parentClassTable), "scriptMixin");
    const bool parentScriptMixin =
        is<bool>(rawParentScriptMixin) && as<bool>(rawParentScriptMixin);
    const RuntimeValue rawLocalScriptMixin =
        rawGet(ludork::runtime::reference::intern(classAttrs), "scriptMixin");
    const bool hasLocalScriptMixin = !rawLocalScriptMixin.isNil();
    if (hasLocalScriptMixin && !is<bool>(rawLocalScriptMixin)) {
        throw std::runtime_error("scriptMixin must be a boolean: " + classPath);
    }
    const bool scriptMixin =
        hasLocalScriptMixin ? as<bool>(rawLocalScriptMixin) : parentScriptMixin;
    const bool parentIsBlueprint = parentPath.starts_with(blueprintPrefix);
    if (parentIsBlueprint && hasLocalScriptMixin &&
        scriptMixin != parentScriptMixin) {
        throw std::runtime_error(
            "Blueprint inheritance cannot mix ScriptMixin and graph modes: " +
            classPath + " -> " + parentPath);
    }
    const RuntimeValue rawLocalScriptPath =
        rawGet(ludork::runtime::reference::intern(classAttrs), "scriptPath");
    const bool hasLocalScriptPath = !rawLocalScriptPath.isNil();
    if (hasLocalScriptPath && !is<std::string>(rawLocalScriptPath)) {
        throw std::runtime_error("scriptPath must be a string: " + classPath);
    }
    const std::string localScriptPath =
        hasLocalScriptPath ? as<std::string>(rawLocalScriptPath) : "";
    if (scriptMixin && !parentIsBlueprint && localScriptPath.empty()) {
        throw std::runtime_error(
            "Root ScriptMixin blueprint must declare scriptPath: " + classPath);
    }
    if (scriptMixin && hasLocalScriptPath && localScriptPath.empty()) {
        throw std::runtime_error("Local scriptPath must be non-empty: " +
                                 classPath);
    }

    const std::vector<ClassRuntimeState::ClassRecord::ConfigReference>
        references = configReferences(parentClass);

    RuntimeHandle definition = table();
    RuntimeHandle instanceAttrs = table();
    RuntimeHandle copyAttrs = table();
    RuntimeHandle nilAttrs = table();
    RuntimeValue rawMixin = RuntimeValue();
    std::string normalizedScriptPath;
    if (scriptMixin && !localScriptPath.empty()) {
        normalizedScriptPath = normalizeScriptMixinPath(localScriptPath);
        RuntimeValue mixin = loadScriptMixin(classPath, normalizedScriptPath);
        mergeScriptMixin(parentClassTable, mixin, definition, instanceAttrs,
                         classPath, normalizedScriptPath);
        rawMixin = mixin;
    }
    const BlueprintAttributeDeclarations declarations =
        resolveBlueprintAttributeDeclarations(
            parentClass, rawGet(program, "metadata"), rawMixin,
            normalizedScriptPath, classPath);
    const RuntimeHandle attrMetadata = declarations.metadata;
    applyConfigValues(parentClass, classAttrs, references);
    resolveBlueprintAttributes(parentClass, classAttrs, attrMetadata,
                               classPath);
    rawSet(definition, "__types", declarations.localTypes);
    rawSet(definition,
           ludork::standard::class_runtime::protocol::RUNTIME_METADATA_FIELD,
           declarations.localMetadata);
    for (const auto& entry :
         entries(ludork::runtime::reference::intern(classAttrs))) {
        const RuntimeValue mixinMember = rawGet(definition, entry.first);
        if (kind(mixinMember) == "function") {
            throw std::runtime_error(
                "Blueprint attr cannot replace Mixin method '" +
                as<std::string>(entry.first) + "': " + classPath);
        }
        const RuntimeValue rawFieldMetadata = rawGet(
            ludork::runtime::reference::intern(attrMetadata), entry.first);
        RuntimeValue resolvedValue;
        try {
            resolvedValue =
                cloneAttrValue(parentClass, entry.first, snapshot(entry.second),
                               rawFieldMetadata, RuntimeValue());
        } catch (const std::exception& error) {
            throw std::invalid_argument(
                "Invalid Blueprint '" + classPath + "': attrs." +
                as<std::string>(entry.first) + ": " + error.what());
        }
        if (resolvedValue.isNil() && is<std::string>(entry.first)) {
            const std::string name = as<std::string>(entry.first);
            runtimeReflection().setTyped(definition, name, resolvedValue);
            rawSet(nilAttrs, name, true);
        } else {
            rawSet(definition, entry.first, resolvedValue);
        }
        rawSet(instanceAttrs, entry.first, deepCopy(resolvedValue));
        rawSet(copyAttrs, entry.first, true);
    }

    if (!scriptMixin) {
        rawSet(definition, "__blueprintDispatch", rawGet(program, "dispatch"));
        for (const auto& [key, method] :
             entries(intern(rawGet(program, "methods")))) {
            if (isScriptMixinReservedName(as<std::string>(key)) ||
                !rawGet(definition, key).isNil()) {
                throw std::invalid_argument("Invalid Blueprint event '" +
                                            as<std::string>(key) + "' in " +
                                            classPath);
            }
            rawSet(definition, key, method);
        }
    }
    rawSet(definition, "_GENERATED_CLASS", true);
    rawSet(definition, "__blueprintClassPath", classPath);
    rawSet(
        definition, "init",
        callback(
            [state = ludork::runtime::RuntimeScope().state(), classPath](
                const RuntimeValue::Array& arguments) -> RuntimeValue::Array {
                if (arguments.empty()) {
                    throw std::invalid_argument(
                        "Generated initialiser requires self");
                }
                RuntimeValue::Array parameters(arguments.begin() + 1,
                                               arguments.end());
                initializeGeneratedInstance(state, classPath, arguments.front(),
                                            parameters);
                return {};
            }));
    RuntimeHandle bases = table();
    rawSet(bases, 1, parentClass);
    RuntimeValue generatedClass = finalizeClass(definition, bases);
    targetClass = generatedClass;

    auto record = std::make_shared<ClassRuntimeState::ClassRecord>();
    record->classType = intern(generatedClass);
    record->definition = definitionData;
    record->parentClass = intern(parentClass);
    record->parentRecord = state.records.at(parentPath);
    record->configReferences = references;
    try {
        record->hasComponents = components::registerBlueprintComponents(
            generatedClass, parentClass, rawGet(program, "components"),
            rawGet(program, "componentOverrides"));
    } catch (const std::exception& error) {
        throw std::invalid_argument("Invalid Blueprint '" + classPath +
                                    "': " + error.what());
    }
    for (const auto& [key, value] : entries(instanceAttrs)) {
        if (is<std::string>(key)) {
            record->attributes.push_back(
                compileAttributePlan(as<std::string>(key), value, parentClass,
                                     rawGet(attrMetadata, key), RuntimeValue(),
                                     boolean(rawGet(copyAttrs, key))));
        }
    }
    for (const auto& [key, value] : entries(nilAttrs)) {
        if (is<std::string>(key)) {
            record->attributes.push_back(
                {as<std::string>(key), RuntimeValue(), std::nullopt, {}});
        }
    }
    record->scriptTable = rawMixin;
    record->scriptPath = normalizedScriptPath;
    record->parentInit =
        !RuntimeValue(record->parentRecord->parentClass).isNil()
            ? record->parentRecord->parentInit
            : intern(get(intern(parentClass), "init"));
    rawSet(program, "classType", generatedClass);
    state.records.emplace(classPath, std::move(record));
    indexClassPath(state, classPath, true);
    return {generatedClass, definitionData};
}

}  // namespace ludork::runtime::class_runtime_detail
