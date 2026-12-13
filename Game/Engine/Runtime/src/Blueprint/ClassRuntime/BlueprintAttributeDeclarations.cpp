#include "BlueprintAttributeDeclarations.hpp"

#include "ClassRuntimeInternal.hpp"
#include "Metadata/EnumSchema.hpp"
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/TypedDataService.hpp>
#include <StringUtils.hpp>

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace ludork::runtime::class_runtime_detail {

namespace {

[[noreturn]] void invalid(const std::string& classPath,
                          const std::string& message) {
    throw std::invalid_argument("Invalid Blueprint '" + classPath +
                                "': " + message);
}

void requireObject(const RuntimeValue& value, const std::string& classPath,
                   const std::string& name) {
    const RuntimeValue snapshot = reference::snapshot(value);
    if (!reference::isTable(value) || snapshot.view().array().has_value()) {
        invalid(classPath, name + " must be an object");
    }
    for (const auto& [key, item] :
         reference::entries(reference::intern(value))) {
        if (!reference::is<std::string>(key)) {
            invalid(classPath, name + " must use string keys");
        }
    }
}

bool identifier(const std::string& name) {
    return !name.empty() && ludork::standard::trimCharacters(name) == name &&
           (name.front() < '0' || name.front() > '9');
}

void validateExtraType(const TypeSchema& type) {
    if (type.kind == TypeSchema::Kind::Optional) {
        throw std::invalid_argument(
            "optional is not an attribute declaration schema");
    }
    if (type.kind == TypeSchema::Kind::Enum) {
        const RuntimeValue typeSchema(
            RuntimeValue::Map{{"enum", RuntimeValue(type.name)}});
        const RuntimeValue constants = reference::snapshot(
            typedDataService().resolveMetadataType(typeSchema));
        static_cast<void>(detail::enumValueType(constants.view(), type));
        return;
    }
    if (!type.arguments.empty()) {
        for (const TypeSchema& argument : type.arguments) {
            validateExtraType(argument);
        }
        return;
    }
    const std::string name =
        type.module.empty() ? type.name : type.module + "." + type.name;
    const RuntimeValue namedType(name);
    if (name != "function" && name != "event" &&
        !typedDataService().isStandardValueType(namedType.view()) &&
        typedDataService().resolveMetadataType(namedType).isNil()) {
        throw std::invalid_argument("unknown extra attribute type '" + name +
                                    "'");
    }
}

void validateSchemaValue(RuntimeValueView value, const std::string& classPath,
                         const std::string& name) {
    if (value.isNil()) {
        invalid(classPath, "null type schema in " + name);
    }
    if (const auto array = value.array()) {
        for (RuntimeValueView item : *array) {
            validateSchemaValue(item, classPath, name);
        }
    } else if (const auto map = value.map()) {
        for (const auto& [key, item] : *map) {
            validateSchemaValue(item, classPath, name);
        }
    }
}

}  // namespace

BlueprintAttributeDeclarations resolveBlueprintAttributeDeclarations(
    const RuntimeValue& parentClass, const RuntimeValue& rawDeclarations,
    const RuntimeValue& mixin, const std::string& scriptPath,
    const std::string& classPath) {
    requireObject(rawDeclarations, classPath, "compiled metadata");
    BlueprintAttributeDeclarations result{reference::table(),
                                          reference::intern(rawDeclarations),
                                          reference::table()};
    const auto names = reference::arrayValues(
        reference::rawGet(result.localMetadata, "attrs"));
    if (!names) {
        invalid(classPath, "compiled metadata attrs must be an ordered array");
    }
    std::string module;
    if (!scriptPath.empty()) {
        module = "Mixins." + scriptPath.substr(0, scriptPath.size() - 4);
        std::replace(module.begin(), module.end(), '/', '.');
    }
    std::unordered_set<std::string> declared;
    for (const auto& item : *names) {
        if (!reference::is<std::string>(item)) {
            invalid(classPath, "attribute name must be a string");
        }
        const auto name = reference::as<std::string>(item);
        if (!identifier(name) || isScriptMixinReservedName(name) ||
            !declared.insert(name).second) {
            invalid(classPath, "invalid or repeated attribute '" + name + "'");
        }
        const auto field = reference::rawGet(result.localMetadata, name);
        requireObject(field, classPath, name);
        const auto member = reference::intern(field);
        const RuntimeValue type =
            reference::snapshot(reference::rawGet(member, "type"));
        validateSchemaValue(type.view(), classPath, name);
        try {
            validateExtraType(typedDataService().compileType(type.view()));
        } catch (const std::exception& error) {
            invalid(classPath, name + ".type: " + error.what());
        }
        const RuntimeValue rawModule = reference::rawGet(member, "module");
        const RuntimeValue mixinValue =
            mixin.isNil() ? RuntimeValue()
                          : reference::rawGet(reference::intern(mixin), name);
        if (rawModule.isNil()) {
            if (!typedDataService()
                     .resolveAttrMetadata(parentClass, name)
                     .isNil() ||
                !reference::get(reference::intern(parentClass), name).isNil() ||
                !mixinValue.isNil()) {
                invalid(classPath,
                        "attribute declaration conflicts with an existing "
                        "member: " +
                            name);
            }
            reference::rawSet(result.localTypes, name, type);
        } else {
            if (module.empty() || !reference::is<std::string>(rawModule) ||
                reference::as<std::string>(rawModule) != module ||
                reference::isFunction(mixinValue)) {
                invalid(classPath, "invalid Mixin field: " + name);
            }
            for (const auto& ancestor :
                 reference::classMro(reference::intern(parentClass))) {
                const auto types =
                    reference::rawGet(reference::intern(ancestor), "__types");
                if (reference::isTable(types) &&
                    !reference::rawGet(reference::intern(types), name)
                         .isNil()) {
                    invalid(
                        classPath,
                        "Mixin metadata conflicts with inherited attrDefs: " +
                            name);
                }
            }
        }
        const auto descriptor = reference::table();
        reference::rawSet(descriptor, "type", type);
        reference::rawSet(descriptor, "module", rawModule);
        reference::rawSet(descriptor, "component",
                          reference::rawGet(member, "component"));
        reference::rawSet(descriptor, "metadata", member);
        reference::rawSet(result.metadata, name, descriptor);
    }
    return result;
}

void resolveBlueprintAttributes(const RuntimeValue& parentClass,
                                const RuntimeValue& attributes,
                                const RuntimeHandle& metadata,
                                const std::string& classPath) {
    requireObject(attributes, classPath, "attrs");
    for (const auto& [key, value] :
         reference::entries(reference::intern(attributes))) {
        const std::string name = reference::as<std::string>(key);
        if (!reference::rawGet(metadata, name).isNil()) {
            continue;
        }
        const auto field =
            typedDataService().resolveAttrMetadata(parentClass, name);
        if (!reference::isTable(field)) {
            invalid(classPath, "undeclared attribute '" + name + "'");
        }
        reference::rawSet(metadata, name, field);
    }
}

}  // namespace ludork::runtime::class_runtime_detail
