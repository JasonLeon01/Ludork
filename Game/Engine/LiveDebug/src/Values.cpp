#include "Values.hpp"
#include "ComponentList.hpp"

#include <Runtime/RuntimeValue.hpp>
#include <Runtime/TypeSchema.hpp>
#include <Runtime/TypedDataService.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ludork::live_debug {
namespace {

using runtime::TypeSchema;
using Kind = TypeSchema::Kind;

constexpr int maximumDepth = 16;
constexpr lua_Integer maximumSequenceLength = 1024;
constexpr std::size_t nodeBudget = 1024;
constexpr std::size_t stringByteBudget = 65536;

constexpr std::string_view dataTypes[] = {
    "AutoSoundParams", "SurfaceProperties", "SoundFilter", "MusicFilter"};
constexpr std::string_view standardTypes[] = {
    "any",    "nil",        "bool",  "int",   "float", "number",  "double",
    "string", "file",       "table", "Pair",  "pair",  "List",    "Array",
    "Dict",   "Dictionary", "Map",   "Tuple", "Union", "Optional"};
constexpr std::string_view sfTypes[] = {
    "IntRect",  "FloatRect", "Color",    "Angle",    "Vector2i", "Vector2u",
    "Vector2f", "Vector2b",  "Vector3i", "Vector3u", "Vector3f", "Vector3b"};
constexpr std::string_view identityFields[] = {"ID",
                                               "tag",
                                               "mapTag",
                                               "runtimeId",
                                               "parent",
                                               "children",
                                               "classVarChanges",
                                               "scriptMixin",
                                               "scriptPath",
                                               "components",
                                               "componentOverrides"};

template <std::size_t Size>
bool contains(const std::string_view (&names)[Size], std::string_view name) {
    return std::find(names, names + Size, name) != names + Size;
}

struct Environment {
    lua_State* state;
    LuaValue engine = LuaValue::module(state, "Engine");
    LuaValue classes = LuaValue::global(state, "Class");
    LuaValue sf = LuaValue::global(state, "sf");
    LuaValue nullValue = LuaValue::module(state, "cjson").get("null");
    LuaValue list = LuaValue::global(state, "list");
    LuaValue tuple = LuaValue::global(state, "tuple");
    LuaValue dict = LuaValue::global(state, "dict");
    LuaValue getMetatable = LuaValue::global(state, "getmetatable");
    LuaValue setMetatable = LuaValue::global(state, "setmetatable");
    LuaValue arrayMetatable = getMetatable.call(list.call().method("toTable"));
};

struct Budget {
    LuaValue visited;
    std::size_t nodes = nodeBudget;
    std::size_t bytes = stringByteBudget;

    bool consumeString(const LuaValue& text) {
        const std::size_t length = text.size();
        if (length > bytes) {
            return false;
        }
        bytes -= length;
        return true;
    }
};

bool isDataType(const TypeSchema& type, const LuaValue& module) {
    return type.kind == Kind::Named && contains(dataTypes, type.name) &&
           (type.module == "Engine" ||
            (type.module.empty() && module.type() == LUA_TSTRING &&
             module.string() == "Engine"));
}

bool supported(const TypeSchema& type, const LuaValue& module) {
    if (type.kind == Kind::Named) {
        return (type.module.empty() && contains(standardTypes, type.name)) ||
               (type.module == "sf" && contains(sfTypes, type.name)) ||
               isDataType(type, module);
    }
    return type.kind != Kind::Enum &&
           std::all_of(type.arguments.begin(), type.arguments.end(),
                       [&module](const TypeSchema& child) {
                           return supported(child, module);
                       });
}

struct FieldType {
    std::string name;
    std::optional<TypeSchema> schema;
};

FieldType fieldType(const Environment& env, const LuaValue& descriptor) {
    const LuaValue declared = descriptor.get("type");
    FieldType result;
    try {
        result.name =
            env.engine.get("metadataTypeName").call(declared).string();
        if (result.name.find("Enum[") != std::string::npos) {
            return result;
        }
        const RuntimeValue source(result.name);
        result.schema = typedDataService().compileType(source);
    } catch (const std::exception&) {
        if (result.name.empty()) {
            result.name = declared.type() == LUA_TSTRING && declared.size() > 0
                              ? declared.string()
                              : "unknown";
        }
        return result;
    }
    if (!supported(*result.schema, descriptor.get("module"))) {
        result.schema.reset();
    }
    return result;
}

LuaValue array(lua_State* state, std::initializer_list<LuaValue> values) {
    const LuaValue result = LuaValue::table(state);
    int index = 1;
    for (const LuaValue& value : values) {
        result.set(index++, value);
    }
    return result;
}

LuaValue sfSnapshot(const Environment& env, const LuaValue& value) {
    const LuaValue isInstance = env.classes.get("isInstance");
    for (std::string_view name : sfTypes) {
        if (!isInstance.call(value, env.sf.get(name)).boolean()) {
            continue;
        }
        if (name == "IntRect" || name == "FloatRect") {
            const LuaValue position = value.get("position");
            const LuaValue size = value.get("size");
            const auto rect =
                array(env.state, {position.get("x"), position.get("y"),
                                  size.get("x"), size.get("y")});
            return name == "IntRect" ? array(env.state, {rect}) : rect;
        }
        if (name == "Color") {
            return array(env.state, {value.get("r"), value.get("g"),
                                     value.get("b"), value.get("a")});
        }
        if (name == "Angle") {
            return value.method("asDegrees");
        }
        if (name.starts_with("Vector3")) {
            return array(env.state,
                         {value.get("x"), value.get("y"), value.get("z")});
        }
        return array(env.state, {value.get("x"), value.get("y")});
    }
    return {};
}

using Entries = std::vector<std::pair<LuaValue, LuaValue>>;

bool packedSequence(const LuaValue& length, const Entries& entries) {
    if (!length.isInteger() || length.integer() < 0 ||
        length.integer() > maximumSequenceLength) {
        return false;
    }
    const lua_Integer size = length.integer();
    return std::all_of(entries.begin(), entries.end(),
                       [size](const auto& entry) {
                           const LuaValue& key = entry.first;
                           return (key.type() == LUA_TSTRING &&
                                   key.size() == 1 && key.string() == "n") ||
                                  (key.isInteger() && key.integer() >= 1 &&
                                   key.integer() <= size);
                       });
}

LuaValue encode(const Environment& env, const LuaValue& value, Budget& budget,
                int depth);

LuaValue encodeObject(const Environment& env, const LuaValue& value,
                      Budget& budget, int depth) {
    const LuaValue metatable = env.getMetatable.call(value);
    const bool plain = value.type() == LUA_TTABLE &&
                       (metatable.isNil() || metatable == env.arrayMetatable);
    const LuaValue isInstance = env.classes.get("isInstance");
    const bool sequence =
        !plain && (isInstance.call(value, env.list).boolean() ||
                   isInstance.call(value, env.tuple).boolean());
    const bool dictionary =
        !plain && !sequence && isInstance.call(value, env.dict).boolean();
    Entries entries;
    if (plain || sequence || dictionary) {
        entries = value.entries(budget.nodes + 2);
    } else {
        const LuaValue snapshot = sfSnapshot(env, value);
        if (!snapshot.isNil()) {
            return encode(env, snapshot, budget, depth + 1);
        }
        const LuaValue dataType = env.classes.get("type").call(value);
        if (std::none_of(std::begin(dataTypes), std::end(dataTypes),
                         [&](std::string_view name) {
                             return dataType == env.engine.get(name);
                         })) {
            return {};
        }
        entries = env.engine.get("getAttrMetadata")
                      .call(dataType)
                      .entries(budget.nodes + 1);
        for (auto& [key, descriptor] : entries) {
            if (!fieldType(env, descriptor).schema) {
                return {};
            }
            descriptor = value.get(key);
        }
    }

    const LuaValue result = LuaValue::table(env.state);
    const LuaValue length = plain ? value.rawGet("n") : LuaValue{};
    if (packedSequence(length, entries)) {
        env.setMetatable.call(result, env.arrayMetatable);
        for (lua_Integer index = 1; index <= length.integer(); ++index) {
            const LuaValue encoded =
                encode(env, value.rawGet(index), budget, depth + 1);
            if (encoded.isNil()) {
                return {};
            }
            result.set(index, encoded);
        }
        return result;
    }

    if (sequence || (plain && metatable == env.arrayMetatable)) {
        env.setMetatable.call(result, env.arrayMetatable);
    }
    bool stringKeys = false;
    lua_Integer maximumIndex = 0;
    for (const auto& [key, item] : entries) {
        if (key.type() == LUA_TSTRING) {
            if (maximumIndex != 0 || !budget.consumeString(key)) {
                return {};
            }
            stringKeys = true;
        } else if (!dictionary && !stringKeys && key.isInteger() &&
                   key.integer() > 0 &&
                   key.integer() <= maximumSequenceLength) {
            maximumIndex = std::max(maximumIndex, key.integer());
        } else {
            return {};
        }
        const LuaValue encoded = encode(env, item, budget, depth + 1);
        if (encoded.isNil()) {
            return {};
        }
        result.set(key, encoded);
    }
    if (maximumIndex != 0 &&
        static_cast<std::size_t>(maximumIndex) != entries.size()) {
        return {};
    }
    return result;
}

LuaValue encode(const Environment& env, const LuaValue& value, Budget& budget,
                int depth) {
    if (budget.nodes == 0 || depth > maximumDepth) {
        return {};
    }
    --budget.nodes;
    if (value.isNil() || value == env.nullValue) {
        return env.nullValue;
    }
    switch (value.type()) {
        case LUA_TSTRING:
            return budget.consumeString(value) ? value : LuaValue{};
        case LUA_TBOOLEAN:
            return value;
        case LUA_TNUMBER:
            return std::isfinite(value.number()) ? value : LuaValue{};
        case LUA_TTABLE:
        case LUA_TUSERDATA:
            break;
        default:
            return {};
    }
    if (budget.visited.get(value).truthy()) {
        return {};
    }
    budget.visited.set(value, true);
    const LuaValue result = encodeObject(env, value, budget, depth);
    budget.visited.set(value, nullptr);
    return result;
}

LuaValue encode(const Environment& env, const LuaValue& value) {
    Budget budget{LuaValue::table(env.state)};
    return encode(env, value, budget, 0);
}

LuaValue branchTag(lua_State* state, const TypeSchema& type) {
    if (type.kind == Kind::Named) {
        return LuaValue::of(state, type.module.empty()
                                       ? type.name
                                       : type.module + "." + type.name);
    }
    const LuaValue tag = LuaValue::table(state);
    if (type.kind == Kind::List || type.kind == Kind::Dictionary ||
        type.kind == Kind::Optional) {
        const char* key = type.kind == Kind::List         ? "list"
                          : type.kind == Kind::Dictionary ? "dict"
                                                          : "optional";
        tag.set(key, branchTag(state, type.arguments.front()));
    } else {
        const LuaValue entries = LuaValue::table(state);
        int index = 1;
        for (const TypeSchema& argument : type.arguments) {
            entries.set(index++, branchTag(state, argument));
        }
        tag.set(type.kind == Kind::Tuple ? "tuple" : "union", entries);
    }
    return tag;
}

bool matchesBranch(const Environment& env, const LuaValue& value,
                   const TypeSchema& branch, const LuaValue& tag,
                   const LuaValue& module) {
    if (value.isNil() || value == env.nullValue) {
        return branch.kind == Kind::Named && branch.module.empty() &&
               (branch.name == "nil" || branch.name == "any");
    }
    try {
        env.engine.get("resolveRuntimeTypedValue").call(value, tag, module);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool isContainer(const TypeSchema& type) {
    return type.kind == Kind::Tuple || type.kind == Kind::List ||
           type.kind == Kind::Dictionary;
}

const TypeSchema* itemType(const TypeSchema& type, const LuaValue& key) {
    if (type.kind != Kind::Tuple) {
        return &type.arguments.front();
    }
    if (!key.isInteger() || key.integer() < 1 ||
        static_cast<std::size_t>(key.integer()) > type.arguments.size()) {
        return nullptr;
    }
    return &type.arguments[static_cast<std::size_t>(key.integer() - 1)];
}

LuaValue recordDescriptors(const Environment& env, const TypeSchema& type) {
    return env.engine.get("getAttrMetadata").call(env.engine.get(type.name));
}

LuaValue typedSnapshot(const Environment& env, const LuaValue& value,
                       const LuaValue& encoded, const TypeSchema& type,
                       const LuaValue& module) {
    if (type.kind == Kind::Optional) {
        return typedSnapshot(env, value, encoded, type.arguments.front(),
                             module);
    }
    if (type.kind == Kind::Union) {
        for (const TypeSchema& branch : type.arguments) {
            const LuaValue tag = branchTag(env.state, branch);
            if (matchesBranch(env, value, branch, tag, module)) {
                const LuaValue result = LuaValue::table(env.state);
                result.set("$type", tag);
                result.set("$value",
                           typedSnapshot(env, value, encoded, branch, module));
                return result;
            }
        }
        throw std::invalid_argument(
            "Runtime value does not match its declared union");
    }
    if (value.isNil() || value == env.nullValue) {
        return encoded;
    }
    if (isContainer(type)) {
        if (type.kind != Kind::Dictionary) {
            env.setMetatable.call(encoded, env.arrayMetatable);
        }
        for (const auto& [key, item] : encoded.entries()) {
            const TypeSchema* child = itemType(type, key);
            if (!child) {
                throw std::invalid_argument("Invalid tuple index");
            }
            encoded.set(
                key, typedSnapshot(env, value.get(key), item, *child, module));
        }
    } else if (isDataType(type, module)) {
        const LuaValue descriptors = recordDescriptors(env, type);
        for (const auto& [key, item] : encoded.entries()) {
            const LuaValue descriptor = descriptors.get(key);
            const auto child = fieldType(env, descriptor).schema;
            if (!child) {
                throw std::invalid_argument("Unsupported record type");
            }
            encoded.set(key, typedSnapshot(env, value.get(key), item, *child,
                                           descriptor.get("module")));
        }
    }
    return encoded;
}

LuaValue fieldSnapshot(const Environment& env, const LuaValue& value,
                       const TypeSchema& type, const LuaValue& module) {
    const LuaValue encoded = encode(env, value);
    if (encoded.isNil()) {
        return {};
    }
    try {
        return typedSnapshot(env, value, encoded, type, module);
    } catch (const std::exception&) {
        return {};
    }
}

bool literalInput(const Environment& env, const LuaValue& value,
                  const TypeSchema& type, const LuaValue& module) {
    if (value.isNil() || value == env.nullValue) {
        return true;
    }
    if (type.kind == Kind::Optional) {
        return literalInput(env, value, type.arguments.front(), module);
    }
    if (value.type() == LUA_TSTRING) {
        return type.kind == Kind::Named && type.module.empty() &&
               (type.name == "any" || type.name == "string" ||
                type.name == "file");
    }
    if (type.kind == Kind::Union) {
        if (value.type() != LUA_TTABLE || value.get("$type").isNil()) {
            return false;
        }
        const LuaValue typeName = env.engine.get("metadataTypeName");
        const LuaValue selected = typeName.call(value.get("$type"));
        for (const TypeSchema& branch : type.arguments) {
            if (typeName.call(branchTag(env.state, branch)) == selected) {
                return literalInput(env, value.get("$value"), branch, module);
            }
        }
        return false;
    }
    if (isContainer(type)) {
        if (value.type() != LUA_TTABLE) {
            return false;
        }
        for (const auto& [key, item] : value.entries()) {
            const TypeSchema* child = itemType(type, key);
            if (!child || !literalInput(env, item, *child, module)) {
                return false;
            }
        }
    } else if (isDataType(type, module) && value.type() == LUA_TTABLE) {
        const LuaValue descriptors = recordDescriptors(env, type);
        for (const auto& [key, item] : value.entries()) {
            const LuaValue descriptor = descriptors.get(key);
            if (descriptor.isNil()) {
                return false;
            }
            const auto child = fieldType(env, descriptor).schema;
            if (!child ||
                !literalInput(env, item, *child, descriptor.get("module"))) {
                return false;
            }
        }
    }
    return true;
}

LuaValue decorators(const LuaValue& metadata) {
    return metadata.isNil() ? LuaValue{} : metadata.get("Meta");
}

bool readOnly(const LuaValue& metadata) {
    const auto flag = [](const LuaValue& table, std::string_view key) {
        const LuaValue value = table.isNil() ? LuaValue{} : table.get(key);
        return value.type() == LUA_TBOOLEAN && value.boolean();
    };
    return flag(metadata, "readOnly") || flag(decorators(metadata), "ReadOnly");
}

LuaValue descriptorsFor(const Environment& env, const LuaValue& actor,
                        bool component = false) {
    const LuaValue actorType = env.classes.get("type").call(actor);
    if (actorType.type() != LUA_TTABLE) {
        throw std::invalid_argument("Actor runtime type must be a class");
    }
    std::unordered_set<std::string> invalid;
    for (const LuaValue& base :
         env.classes.get("getMro").call(actorType).items()) {
        const LuaValue metadata =
            env.engine.get("getClassTypeMetadata").call(base);
        if (!metadata.isNil()) {
            const LuaValue names = metadata.get("InvalidVars");
            if (!names.isNil()) {
                for (const LuaValue& name : names.items()) {
                    invalid.insert(name.string());
                }
            }
        }
    }
    const LuaValue result = LuaValue::table(env.state);
    for (const auto& [key, descriptor] :
         env.engine.get("getAttrMetadata").call(actorType).entries()) {
        const std::string name = key.string();
        const LuaValue meta = decorators(descriptor.get("metadata"));
        if ((component ? name != "name" : !contains(identityFields, name)) &&
            !invalid.contains(name) && !name.starts_with('_') &&
            (meta.isNil() || !meta.get("BlueprintOnly").truthy())) {
            result.set(key, descriptor);
        }
    }
    return result;
}

constexpr std::string_view componentPrefix = "__component:";

bool particleResource(const Environment& env, const LuaValue& component,
                      const std::string& field, const LuaValue& descriptor) {
    if (field != "resource" ||
        !env.classes.get("isInstance")
             .call(component, env.engine.get("EmitterComponent"))
             .boolean()) {
        return false;
    }
    const auto type = descriptor.get("type");
    return type.type() == LUA_TTABLE &&
           type.get("enum") == LuaValue::of(env.state, "Enums.Particle");
}

void readComponents(const Environment& env, const LuaValue& actor,
                    const LuaValue& values, const LuaValue& schema) {
    const LuaValue api =
        LuaValue::module(env.state, "GlobalFunctions").get("Components");
    const LuaValue definitions =
        api.get("getComponentDefinitions")
            .call(env.classes.get("type").call(actor), false);
    int order = 0;
    for (const LuaValue& component : actor.get("components").items()) {
        const LuaValue definition = definitions.get(++order);
        const LuaValue name = component.get("name");
        if (definition.isNil() || name != definition.get("name")) {
            throw std::invalid_argument(
                "Mismatched Actor component definition");
        }
        const LuaValue members = LuaValue::table(env.state);
        const LuaValue field = LuaValue::table(env.state);
        for (const auto& [member, descriptor] :
             descriptorsFor(env, component, true).entries()) {
            if (readOnly(descriptor.get("metadata"))) {
                continue;
            }
            const auto key = member.string();
            if (ComponentList::supports(component, key)) {
                field.set("collection",
                          ComponentList(component, key).summary());
                continue;
            }
            if (particleResource(env, component, key, descriptor)) {
                members.set(member, component.get(member));
                continue;
            }
            const FieldType type = fieldType(env, descriptor);
            if (!type.schema) {
                continue;
            }
            const LuaValue value =
                fieldSnapshot(env, component.get(member), *type.schema,
                              descriptor.get("module"));
            if (!value.isNil()) {
                members.set(member, value);
            }
        }
        const std::string key = std::string(componentPrefix) + name.string();
        field.set("component", true);
        field.set("order", order);
        field.set("type", definition.get("type"));
        field.set("componentName", name);
        schema.set(key, field);
        values.set(key, members);
    }
}

void refreshPresentation(const LuaValue& actor, const std::string& name) {
    if (name == "texturePath") {
        const LuaValue path = actor.get(name);
        LuaValue texture;
        if (LuaValue::global(actor.state(), "bool").call(path).boolean()) {
            texture = LuaValue::module(actor.state(), "GlobalCore")
                          .get("TextureManager")
                          .get("load")
                          .call(path);
        }
        actor.method("setTexture", texture, true);
        if (!texture.isNil()) {
            actor.method("setTextureRect", actor.get("defaultRect"));
        }
    } else if (name == "defaultRect") {
        actor.method("setTextureRect", actor.get(name));
    } else if (name == "defaultTranslation") {
        actor.method("setTranslation", actor.get(name));
    } else if (name == "defaultRotation") {
        actor.method("setRotation", actor.get(name));
    } else if (name == "defaultScale") {
        actor.method("setScale", actor.get(name));
    } else if (name == "defaultOrigin") {
        actor.method("setOrigin", actor.get(name));
    } else if (name == "visible") {
        actor.method("setVisible", actor.get(name), false);
    } else if (name == "animatable") {
        actor.method("setAnimatable", actor.get(name), false);
    } else if (name == "tickable") {
        actor.method("setTickable", actor.get(name), false);
    } else if (name == "collisionEnabled") {
        actor.method("setCollisionEnabled", actor.get(name));
    } else if (name == "autoSoundParams") {
        actor.method("normaliseAutoSoundParams");
    }
}

void writeMember(const Environment& env, const LuaValue& actor,
                 const LuaValue& name, const LuaValue& value, bool component) {
    if (name.type() != LUA_TSTRING) {
        throw std::invalid_argument("Variable name must be a string");
    }
    const std::string field = name.string();
    const LuaValue descriptor = descriptorsFor(env, actor, component).get(name);
    if (descriptor.isNil()) {
        throw std::invalid_argument("Variable is not editable: " + field);
    }
    if (readOnly(descriptor.get("metadata"))) {
        throw std::invalid_argument("Variable is read-only: " + field);
    }
    if (component && particleResource(env, actor, field, descriptor)) {
        const auto key = value.string();
        if (!key.empty()) {
            const auto choices =
                LuaValue::module(env.state, "Enums.Particle").entries();
            if (std::none_of(choices.begin(), choices.end(),
                             [&value](const auto& option) {
                                 return option.second == value;
                             })) {
                throw std::invalid_argument("Unknown particle resource: " +
                                            key);
            }
            env.engine.get("Emitter").get("new").call(key);
        }
        env.engine.get("setRuntimeTypedAttribute").call(actor, name, value);
        return;
    }
    const LuaValue module = descriptor.get("module");
    const auto type = fieldType(env, descriptor).schema;
    const LuaValue current = type ? actor.get(name) : LuaValue{};
    if (!type || fieldSnapshot(env, current, *type, module).isNil()) {
        throw std::invalid_argument("Variable cannot be represented as JSON: " +
                                    field);
    }
    const LuaValue input = encode(env, value);
    if (input.isNil() || !literalInput(env, input, *type, module)) {
        throw std::invalid_argument(
            "Variable input cannot be represented safely: " + field);
    }
    const LuaValue previous = !component && field == "surfaceProperties"
                                  ? current.method("copy")
                                  : current;
    const LuaValue resolved =
        env.engine.get("resolveTypedDataValue")
            .call(value == env.nullValue ? LuaValue{} : value,
                  descriptor.get("type"), nullptr, module, false);
    if (encode(env, resolved).isNil()) {
        throw std::invalid_argument(
            "Variable value cannot be represented safely: " + field);
    }
    env.engine.get("setRuntimeTypedAttribute").call(actor, name, resolved);
    if (component) {
        return;
    }
    refreshPresentation(actor, field);
    const LuaValue changed = actor.get("onAttributeChanged");
    if (changed.type() == LUA_TFUNCTION) {
        changed.call(actor, name, previous);
    }
    const LuaValue map = actor.method("getMap");
    if (!map.isNil()) {
        map.method("markPassabilityDirty");
    }
}

}  // namespace

LuaValue readValues(const LuaValue& actor, const std::string& actorId) {
    const Environment env{actor.state()};
    const LuaValue values = LuaValue::table(env.state);
    const LuaValue schema = LuaValue::table(env.state);
    for (const auto& [name, descriptor] :
         descriptorsFor(env, actor).entries()) {
        const LuaValue module = descriptor.get("module");
        const FieldType type = fieldType(env, descriptor);
        const LuaValue encoded =
            type.schema
                ? fieldSnapshot(env, actor.get(name), *type.schema, module)
                : LuaValue{};
        if (encoded.isNil()) {
            values.set(name, "<runtime " + type.name + ">");
        } else {
            values.set(name, encoded);
        }
        const LuaValue metadata = descriptor.get("metadata");
        const LuaValue encodedMetadata = metadata.isNil()
                                             ? LuaValue::table(env.state)
                                             : encode(env, metadata);
        const LuaValue field = encodedMetadata.isNil()
                                   ? LuaValue::table(env.state)
                                   : encodedMetadata;
        field.set("type", type.name);
        field.set("module", module);
        field.set("readOnly", encoded.isNil() || encodedMetadata.isNil() ||
                                  readOnly(metadata));
        schema.set(name, field);
    }
    const LuaValue result = LuaValue::table(env.state);
    readComponents(env, actor, values, schema);
    result.set("actorId", actorId);
    result.set("values", values);
    result.set("schema", schema);
    return result;
}

LuaValue componentListPage(const LuaValue& actor, const LuaValue& request) {
    const Environment env{actor.state()};
    const auto component =
        actor.method("findComponentByName", request.get("component").string());
    const auto member = request.get("member").string();
    if (component.isNil() || !ComponentList::supports(component, member)) {
        throw std::invalid_argument("Unknown component list");
    }
    const auto descriptor = descriptorsFor(env, component, true).get(member);
    if (descriptor.isNil() || readOnly(descriptor.get("metadata"))) {
        throw std::invalid_argument("Component list is not editable");
    }
    return ComponentList(component, member).handle(request);
}

void writeValue(const LuaValue& actor, const LuaValue& name,
                const LuaValue& value) {
    const Environment env{actor.state()};
    if (name.type() == LUA_TSTRING &&
        name.string().starts_with(componentPrefix)) {
        const LuaValue component =
            actor.method("findComponentByName",
                         name.string().substr(componentPrefix.size()));
        if (component.isNil() || value.type() != LUA_TTABLE) {
            throw std::invalid_argument(
                "Expected an existing Actor component and a member edit");
        }
        const auto members = value.entries(2);
        if (members.size() != 1) {
            throw std::invalid_argument("Edit one component member at a time");
        }
        writeMember(env, component, members.front().first,
                    members.front().second, true);
        return;
    }
    writeMember(env, actor, name, value, false);
}

}  // namespace ludork::live_debug
