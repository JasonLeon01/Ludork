#include <Runtime/Components/ComponentRuntime.hpp>

#include <Components/ComponentRuntimeCache.hpp>
#include <ClassRuntimeProtocol.hpp>
#include "LuaServices/RuntimeBindingTraits.hpp"
#include "LuaServices/RuntimeReferenceConversion.hpp"
#include <LudorkRuntimeBinding/PureDataCodec.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/TypedDataService.hpp>
#include <UnicodeText.hpp>

extern "C" {
#include <lua.h>
}

#include <algorithm>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace {

using Definition = ComponentRuntimeCache::Definition;
using Lease = ComponentRuntimeCache::Lease;
namespace reference = ludork::runtime::reference;
namespace protocol = ludork::standard::class_runtime::protocol;

RuntimeValue classOption(const RuntimeValue& classType,
                         const std::string& key) {
    const RuntimeValue metadata =
        reference::typeMetadata(reference::intern(classType));
    if (metadata.isNil()) {
        return {};
    }
    const RuntimeValue options =
        reference::rawGet(reference::intern(metadata), "Meta");
    return options.isNil() ? RuntimeValue()
                           : reference::rawGet(reference::intern(options), key);
}

RuntimeValue resolveComponentClass(const std::string& type) {
    const auto separator = type.rfind('.');
    if (separator == std::string::npos || !separator ||
        separator + 1 == type.size()) {
        throw std::invalid_argument("Component type must include the module: " +
                                    type);
    }
    return typedDataService().resolveMetadataType(RuntimeValue(
        RuntimeValue::Array{RuntimeValue(type.substr(0, separator)),
                            RuntimeValue(type.substr(separator + 1))}));
}

std::string requiredString(const RuntimeValue::Map& entry,
                           const std::string& field) {
    const auto found = entry.find(field);
    const auto* value =
        found == entry.end() ? nullptr : found->second.getIf<std::string>();
    if (value == nullptr || value->empty() ||
        ludork::standard::unicode::stripWhitespace(*value) != *value) {
        throw std::invalid_argument("Invalid component " + field);
    }
    for (std::size_t offset = 0; offset < value->size();) {
        const auto cp =
            ludork::standard::unicode::decodeUtf8Codepoint(*value, offset);
        if (cp.value < 0x20 || (cp.value >= 0x7F && cp.value <= 0x9F)) {
            throw std::invalid_argument(
                "Invalid control character in component " + field);
        }
        offset += cp.length;
    }
    return *value;
}

RuntimeData::Map readMembers(const RuntimeValue& config,
                             const std::string& name) {
    const auto members = reference::mapValues(config);
    if (!members) {
        throw std::invalid_argument(
            "Expected an object of component members for " + name);
    }
    RuntimeData::Map result;
    for (const auto& [key, value] : *members) {
        result.emplace(key, reference::data(value));
    }
    return result;
}

RuntimeValue declaredDefault(const RuntimeHandle& field) {
    const auto metadata = reference::rawGet(field, "metadata");
    return metadata.isNil()
               ? RuntimeValue()
               : reference::rawGet(reference::intern(metadata), "default");
}

void resetMaterialParameters(Definition& target,
                             const RuntimeData::Map& members) {
    const auto material = members.find("material");
    if (material == members.end() || members.contains("materialParameters")) {
        return;
    }
    const auto type = resolveComponentClass(target.type);
    if (!runtimeReflection().isSubclass(
            type, resolveComponentClass("Engine.InstancedSpriteComponent"))) {
        return;
    }
    const auto inherited = target.attrs.find("material");
    const auto previous =
        inherited == target.attrs.end()
            ? reference::data(declaredDefault(reference::intern(
                  typedDataService().resolveAttrMetadata(type, "material"))))
            : inherited->second;
    if (!material->second.equals(previous)) {
        target.attrs["materialParameters"] = RuntimeData(RuntimeData::Map{});
    }
}

void applyMembers(Definition& target, RuntimeData::Map members) {
    resetMaterialParameters(target, members);
    for (auto& [key, member] : members) {
        target.attrs.insert_or_assign(key, std::move(member));
    }
}

void appendComponents(std::vector<Definition>& definitions,
                      const RuntimeValue& value) {
    if (value.isNil()) {
        return;
    }
    const auto entries = reference::arrayValues(value);
    if (!entries) {
        throw std::invalid_argument("components must be an ordered array");
    }
    for (const RuntimeValue& raw : *entries) {
        const auto entry = reference::mapValues(raw);
        if (!entry || entry->size() != 3 || !entry->contains("attrs")) {
            throw std::invalid_argument(
                "Expected a component entry with name, type and attrs");
        }
        Definition definition;
        definition.name = requiredString(*entry, "name");
        definition.type = requiredString(*entry, "type");
        applyMembers(definition,
                     readMembers(entry->at("attrs"), definition.name));
        definitions.push_back(std::move(definition));
    }
}

void overrideComponents(std::vector<Definition>& definitions,
                        const RuntimeValue& value) {
    if (value.isNil()) {
        return;
    }
    const auto overrides = reference::mapValues(value);
    if (!overrides) {
        throw std::invalid_argument("componentOverrides must be an object");
    }
    for (const auto& [name, changes] : *overrides) {
        const auto target =
            std::find_if(definitions.begin(), definitions.end(),
                         [&key = name](const Definition& definition) {
                             return definition.name == key;
                         });
        if (target == definitions.end()) {
            throw std::invalid_argument("Unknown inherited component: " + name);
        }
        applyMembers(*target, readMembers(changes, name));
    }
}

bool acceptsMemberTable(const RuntimeValue& type) {
    const auto initializer = reference::get(reference::intern(type), "init");
    if (!reference::isFunction(initializer)) {
        return false;
    }
    ludork::runtime::RuntimeScope scope;
    lua_State* state = scope.state();
    reference::pushValue(state, initializer);
    const bool native = lua_iscfunction(state, -1);
    lua_Debug info{};
    if (!lua_getinfo(state, ">u", &info)) {
        throw std::invalid_argument("Cannot inspect component initializer");
    }
    return !native && (info.isvararg || info.nparams > 1);
}

bool readOnlyMember(const RuntimeValue& descriptor) {
    const RuntimeValue metadata =
        reference::rawGet(reference::intern(descriptor), "metadata");
    if (metadata.isNil()) {
        return false;
    }
    const RuntimeHandle field = reference::intern(metadata);
    const RuntimeValue decorators = reference::rawGet(field, "Meta");
    return reference::boolean(reference::rawGet(field, "readOnly")) ||
           (!decorators.isNil() &&
            reference::boolean(
                reference::rawGet(reference::intern(decorators), "ReadOnly")));
}

std::unordered_set<std::string> getterOnlyProperties(
    const RuntimeValue::Array& hierarchy) {
    std::unordered_set<std::string> result;
    for (auto it = hierarchy.rbegin(); it != hierarchy.rend(); ++it) {
        const auto type = reference::intern(*it);
        if (reference::isNativeType(*it)) {
            const auto names = reference::arrayValues(
                reference::rawGet(type, protocol::NATIVE_PROPERTIES_FIELD));
            if (!names) {
                continue;
            }
            const auto readOnly = reference::mapValues(reference::rawGet(
                type, protocol::NATIVE_READ_ONLY_PROPERTIES_FIELD));
            for (const auto& name : *names) {
                const auto key = reference::as<std::string>(name);
                if (readOnly && readOnly->contains(key)) {
                    result.insert(key);
                } else {
                    result.erase(key);
                }
            }
        } else if (!result.empty()) {
            const auto setters = reference::mapValues(
                reference::rawGet(type, protocol::CLASS_SETTERS_FIELD));
            if (setters) {
                for (const auto& [key, setter] : *setters) {
                    if (reference::isFunction(setter)) {
                        result.erase(key);
                    }
                }
            }
        }
    }
    return result;
}

void compileMembers(Lease& cache, Definition& definition,
                    const RuntimeValue& componentType,
                    const RuntimeValue::Array& hierarchy) {
    const auto fields =
        reference::mapValues(typedDataService().getAttrMetadata(componentType));
    if (!fields) {
        throw std::invalid_argument("Invalid component metadata: " +
                                    definition.type);
    }
    const auto getterOnly = getterOnlyProperties(hierarchy);
    std::unordered_set<std::string> invalid;
    for (const RuntimeValue& ancestor : hierarchy) {
        const auto metadata =
            reference::typeMetadata(reference::intern(ancestor));
        if (metadata.isNil()) {
            continue;
        }
        const auto names = reference::arrayValues(
            reference::rawGet(reference::intern(metadata), "InvalidVars"));
        if (names) {
            for (const auto& name : *names) {
                invalid.insert(reference::as<std::string>(name));
            }
        }
    }
    for (const auto& [name, value] : definition.attrs) {
        if (name == "name" || name.starts_with('_') ||
            !fields->contains(name)) {
            throw std::invalid_argument(
                "Unknown component member: " + definition.name + "." + name);
        }
        if (getterOnly.contains(name) || invalid.contains(name) ||
            readOnlyMember(fields->at(name))) {
            throw std::invalid_argument(
                "Component member is not configurable: " + definition.name +
                "." + name);
        }
    }
    RuntimeValue::Map values;
    const RuntimeHandle prototype = reference::intern(componentType);
    for (const auto& [name, descriptor] : *fields) {
        if (name == "name" || name.starts_with('_') ||
            getterOnly.contains(name)) {
            continue;
        }
        const RuntimeHandle field = reference::intern(descriptor);
        const auto configured = definition.attrs.find(name);
        RuntimeValue value;
        if (configured != definition.attrs.end()) {
            value = RuntimeValue(configured->second);
        } else {
            value = declaredDefault(field);
            if (value.isNil()) {
                if (definition.script) {
                    const RuntimeValue defaultValue =
                        reference::get(prototype, name);
                    if (!defaultValue.isNil()) {
                        values.emplace(name, reference::deepCopy(defaultValue));
                    }
                }
                continue;
            }
            value = reference::snapshot(value);
        }
        const RuntimeValue module = reference::rawGet(field, "module");
        const auto* moduleName = module.getIf<std::string>();
        const RuntimeValue schema =
            reference::snapshot(reference::rawGet(field, "type"));
        RuntimeValue resolved = typedDataService().resolveTypedDataValue(
            value, schema, {}, moduleName ? *moduleName : std::string());
        if (resolved.isNil()) {
            definition.nilFields.push_back(name);
        } else {
            values.emplace(name, std::move(resolved));
        }
    }
    if (definition.script) {
        definition.instancedSprite =
            fields->contains("materialParameters") &&
            runtimeReflection().isSubclass(
                componentType,
                resolveComponentClass("Engine.InstancedSpriteComponent"));
        std::unordered_set<std::string> ordered;
        for (auto it = hierarchy.rbegin(); it != hierarchy.rend(); ++it) {
            const auto metadata =
                reference::typeMetadata(reference::intern(*it));
            if (metadata.isNil()) {
                continue;
            }
            const auto attrs = reference::arrayValues(
                reference::rawGet(reference::intern(metadata), "attrs"));
            if (!attrs) {
                continue;
            }
            for (const auto& attr : *attrs) {
                const auto name = reference::as<std::string>(attr);
                if (values.contains(name) && ordered.insert(name).second) {
                    definition.scriptFields.push_back(name);
                }
            }
        }
        for (const auto& [name, value] : values) {
            if (!ordered.contains(name)) {
                definition.scriptFields.push_back(name);
            }
        }
    }
    definition.valuesSlot = cache.store(RuntimeValue(std::move(values)));
}

void compileComponents(Lease& cache) {
    if (cache.definitions().empty()) {
        cache.complete();
        return;
    }
    const RuntimeValue base = resolveComponentClass("Engine.Component");
    std::unordered_set<std::string> names;
    RuntimeValue::Array uniqueTypes;
    for (Definition& definition : cache.definitions()) {
        if (!names.insert(definition.name).second) {
            throw std::invalid_argument("Duplicate component name: " +
                                        definition.name);
        }
        const RuntimeValue type = resolveComponentClass(definition.type);
        if (type.isNil() || reference::rawEqual(type, base) ||
            !runtimeReflection().isSubclass(type, base)) {
            throw std::invalid_argument("Invalid component type: " +
                                        definition.type);
        }
        const auto hierarchy = reference::classMro(reference::intern(type));
        for (const RuntimeValue& ancestor : hierarchy) {
            if (!reference::boolean(classOption(ancestor, "UniqueComponent"))) {
                continue;
            }
            if (std::any_of(uniqueTypes.begin(), uniqueTypes.end(),
                            [&ancestor](const RuntimeValue& other) {
                                return reference::rawEqual(ancestor, other);
                            })) {
                throw std::invalid_argument("Duplicate unique component: " +
                                            definition.type);
            }
            uniqueTypes.push_back(ancestor);
        }
        definition.classSlot = cache.store(type);
        definition.script = reference::isClass(type);
        definition.passValues = !definition.script || acceptsMemberTable(type);
        compileMembers(cache, definition, type, hierarchy);
    }
    cache.complete();
}

}  // namespace

void ComponentRuntimeCache::Lease::inherit(const Lease& base,
                                           std::size_t first) {
    const auto& entries = base.entry_->definitions;
    for (std::size_t index = first; index < entries.size(); ++index) {
        Definition copy;
        copy.name = entries[index].name;
        copy.type = entries[index].type;
        copy.attrs = entries[index].attrs;
        definitions().push_back(std::move(copy));
    }
}

void ComponentRuntimeCache::Lease::load(const RuntimeValue& classType) {
    if (initialized()) {
        return;
    }
    const auto mro = reference::classMro(reference::intern(classType));
    for (auto it = mro.rbegin(); it != mro.rend(); ++it) {
        if (reference::isClass(*it) &&
            !reference::rawGet(reference::intern(*it), "__blueprintClassPath")
                 .isNil()) {
            Lease base(*it);
            if (!base.initialized()) {
                throw std::invalid_argument(
                    "Missing Blueprint component definitions");
            }
            if (base.entry_->overridesSlot != 0) {
                overrideComponents(definitions(),
                                   base.value(base.entry_->overridesSlot));
            }
            inherit(base, base.entry_->firstLocal);
        } else {
            appendComponents(definitions(), classOption(*it, "Components"));
        }
    }
    compileComponents(*this);
}

void ComponentRuntimeCache::Lease::loadBlueprint(
    const Lease& parent, const RuntimeValue& components,
    const RuntimeValue& overrides) {
    inherit(parent, 0);
    entry_->firstLocal = definitions().size();
    if (!overrides.isNil()) {
        entry_->overridesSlot = store(overrides);
        overrideComponents(definitions(), overrides);
    }
    appendComponents(definitions(), components);
    compileComponents(*this);
}

namespace ludork::runtime::components {

bool registerBlueprintComponents(const RuntimeValue& classType,
                                 const RuntimeValue& parentClass,
                                 const RuntimeValue& components,
                                 const RuntimeValue& overrides) {
    Lease parent(parentClass);
    parent.load(parentClass);
    const bool hasDeclarations =
        !components.isNil() &&
        !reference::rawGet(reference::requireTable(components), 1).isNil();
    const bool hasOverrides =
        !overrides.isNil() &&
        !reference::entries(reference::requireTable(overrides)).empty();
    if ((!parent.definitions().empty() || hasDeclarations || hasOverrides) &&
        !runtimeReflection().isSubclass(
            classType, resolveComponentClass("Engine.Actor"))) {
        throw std::invalid_argument(
            "Only Actor Blueprints can declare or override components");
    }
    Lease cache(classType);
    cache.loadBlueprint(parent, components, overrides);
    return !cache.definitions().empty();
}

RuntimeValue::Array getComponentDefinitions(const RuntimeValue& classType,
                                            bool includeAttributes) {
    Lease cache(classType);
    cache.load(classType);
    RuntimeValue::Array result;
    result.reserve(cache.definitions().size());
    for (const Definition& entry : cache.definitions()) {
        RuntimeValue::Map fields{
            {"name", RuntimeValue(entry.name)},
            {"type", RuntimeValue(entry.type)},
        };
        if (includeAttributes) {
            const RuntimeScope scope;
            fields.emplace("attrs", detail::readRuntimeReference(
                                        binding::writePureDataValue(
                                            lua_glue::StateView(scope.state()),
                                            RuntimeData(entry.attrs))));
        }
        result.emplace_back(std::move(fields));
    }
    return result;
}

}  // namespace ludork::runtime::components
