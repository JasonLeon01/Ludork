#include "BlueprintDebugValues.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <ClassServices.hpp>
#include <ContainerContents.hpp>
#include <JsonRuntimeProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>
#include <UnicodeText.hpp>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::live_debug {
namespace {
namespace classes = standard::class_runtime;
namespace containers = standard::container_runtime;
using Object = lua_glue::Object;
using Table = lua_glue::Table;

constexpr std::size_t MaxRows = 512;
constexpr std::size_t PageRows = 100;
constexpr std::size_t MaxScan = 4096;
constexpr std::size_t MaxReferences = 65536;
constexpr std::size_t MaxEntries = 12;
constexpr std::size_t MaxText = 512;
constexpr std::size_t MaxValue = 1024;
constexpr std::string_view Ellipsis = "…";
constexpr const char* actorFields[] = {"tag",
                                       "speed",
                                       "tickable",
                                       "visible",
                                       "collisionEnabled",
                                       "animatable",
                                       "switchInterval",
                                       "autoSound",
                                       "autoSoundInterval",
                                       "texturePath",
                                       "defaultRotation",
                                       "defaultRect",
                                       "defaultOrigin",
                                       "defaultScale",
                                       "defaultTranslation",
                                       "scriptMixin",
                                       "scriptPath"};
constexpr const char* eventFields[] = {"eventTag", "target", "instigator",
                                       "payload"};
char readersKey;

std::string text(std::string_view source, std::size_t limit = MaxText,
                 bool* truncated = nullptr) {
    std::string result;
    result.reserve(std::min(source.size(), limit));
    std::size_t index = 0;
    while (index < source.size() && result.size() < limit) {
        const unsigned char first = source[index];
        if (first < 32 || first == 127) {
            constexpr char hex[] = "0123456789abcdef";
            result += "\\x";
            result += hex[first >> 4];
            result += hex[first & 15];
            ++index;
            continue;
        }
        if (first < 128) {
            result += static_cast<char>(first);
            ++index;
            continue;
        }
        const std::size_t length = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        auto chunk = source.substr(index, length);
        if (!standard::unicode::isValidUtf8(chunk)) {
            result += "�";
            ++index;
        } else {
            result += chunk;
            index += length;
        }
    }
    if (index < source.size() || result.size() > limit) {
        if (truncated) {
            *truncated = true;
        }
        if (limit < Ellipsis.size()) {
            return {};
        }
        auto cut = std::min(result.size(), limit - Ellipsis.size());
        while (cut && cut < result.size() &&
               (static_cast<unsigned char>(result[cut]) & 0xc0) == 0x80) {
            --cut;
        }
        result.resize(cut);
        result += Ellipsis;
    }
    return result;
}

std::string readString(lua_State* state, int index, bool* truncated = nullptr) {
    if (lua_type(state, index) != LUA_TSTRING) {
        return {};
    }
    std::size_t size{};
    const char* value = lua_tolstring(state, index, &size);
    return text({value, size}, MaxText, truncated);
}

template <typename T>
std::string number(T value) {
    char digits[64];
    const auto result = std::to_chars(digits, digits + sizeof(digits), value);
    return {digits, result.ptr};
}

Object ownField(const Object& owner, std::string_view name) {
    if (!owner.valid()) {
        return {};
    }
    lua_glue::StateView lua(owner.lua_state());
    return classes::rawGetOwnField(lua, owner, lua_glue::MakeObject(lua, name));
}

bool isNative(const Object& value, std::string_view type) {
    if (value.get_type() != lua_glue::Type::Userdata) {
        return false;
    }
    const lua_glue::PushGuard pushed(value);
    auto* state = value.lua_state();
    if (!lua_glue::NativeTypeTable(state, pushed.index()).valid() &&
        !ownField(value, classes::protocol::NATIVE_OBJECTS_FIELD).is<Table>()) {
        return false;
    }
    return lua_glue::NativePointer(state, pushed.index(), type) != nullptr;
}

Object nativeRead(lua_State* state, const char* field,
                  const Object* owner = nullptr) {
    const lua_glue::StackGuard stack(state);
    if (lua_rawgetp(state, LUA_REGISTRYINDEX, &readersKey) != LUA_TTABLE) {
        return {};
    }
    lua_pushstring(state, field);
    lua_rawget(state, -2);
    if (!lua_iscfunction(state, -1)) {
        return {};
    }
    if (owner) {
        owner->push(state);
    }
    if (standard::protectedLuaCall(state, owner ? 1 : 0, 1) != LUA_OK) {
        return {};
    }
    return lua_glue::Read<Object>(state, -1);
}

Table childTable(const Table& parent, const char* field) {
    if (!parent.valid()) {
        return {};
    }
    const Object child = parent.raw_get<Object>(field);
    return child.is<Table>() ? child.as<Table>() : Table{};
}

void remember(lua_State* state, int readers, const Table& source,
              const char* field, const char* slot = nullptr) {
    if (source.valid()) {
        source.raw_get<Object>(field).push(state);
        if (lua_iscfunction(state, -1)) {
            lua_setfield(state, readers, slot ? slot : field);
        } else {
            lua_pop(state, 1);
        }
    }
}

template <typename T>
std::string vectorText(const sf::Vector2<T>& value) {
    return "(" + number(value.x) + ", " + number(value.y) + ")";
}

std::string nativeSummary(const Object& value) {
    const bool actor = isNative(value, "Actor");
    if (actor || isNative(value, "GameplayEventData")) {
        const auto* label = actor ? "Actor" : "GameplayEventData";
        const auto field =
            nativeRead(value.lua_state(), actor ? "tag" : "eventTag", &value);
        if (field.get_type() == lua_glue::Type::String) {
            const lua_glue::PushGuard pushed(field);
            const auto tag = readString(value.lua_state(), pushed.index());
            if (!tag.empty()) {
                return std::string("<") + label + " " + tag + ">";
            }
        }
        return std::string("<") + label + ">";
    }
    if (value.is<const sf::Vector2f*>()) {
        return vectorText(*value.as<const sf::Vector2f*>());
    }
    if (value.is<const sf::Vector2i*>()) {
        return vectorText(*value.as<const sf::Vector2i*>());
    }
    if (value.is<const sf::Vector2u*>()) {
        return vectorText(*value.as<const sf::Vector2u*>());
    }
    if (value.is<const sf::IntRect*>()) {
        const auto& rect = *value.as<const sf::IntRect*>();
        return vectorText(rect.position) + " " + vectorText(rect.size);
    }
    if (value.is<const sf::FloatRect*>()) {
        const auto& rect = *value.as<const sf::FloatRect*>();
        return vectorText(rect.position) + " " + vectorText(rect.size);
    }
    if (value.is<const sf::Color*>()) {
        const auto& color = *value.as<const sf::Color*>();
        return "rgba(" + number(color.r) + ", " + number(color.g) + ", " +
               number(color.b) + ", " + number(color.a) + ")";
    }
    lua_State* state = value.lua_state();
    const auto type = ownField(value, "__class");
    const lua_glue::PushGuard object(value);
    const auto native = lua_glue::NativeTypeTable(state, object.index());
    const Table typeInfo =
        childTable(native, classes::protocol::CLASS_TYPE_FIELD);
    for (const auto& name :
         {ownField(type, "__blueprintClassPath"),
          ownField(type, classes::protocol::CLASS_NAME_FIELD),
          ownField(typeInfo, "name")}) {
        if (name.get_type() == lua_glue::Type::String) {
            const lua_glue::PushGuard pushed(name);
            return "<" + readString(state, pushed.index()) + ">";
        }
    }
    return "<userdata>";
}

LuaValue keep(const Object& item) {
    if (!item.valid()) {
        return {};
    }
    const lua_glue::PushGuard pushed(item);
    return LuaValue::fromStack(item.lua_state(), pushed.index());
}

Object object(lua_State* state, const LuaValue& value) {
    const lua_glue::StackGuard stack(state);
    value.push(state);
    return lua_glue::Read<Object>(state, -1);
}

constexpr std::string_view tracebackPrefix = "\nstack traceback:";

std::string_view stringBytes(lua_State* state, int index) {
    std::size_t size{};
    const char* bytes = lua_tolstring(state, index, &size);
    return {bytes, size};
}

std::string_view withoutTraceback(std::string_view message) {
    const auto index = message.find(tracebackPrefix);
    if (index != std::string_view::npos) {
        return message.substr(0, index);
    }
    if (message.size() == standard::CallbackErrorBufferSize - 1) {
        const auto lastLine = message.rfind('\n');
        if (lastLine != std::string_view::npos &&
            tracebackPrefix.starts_with(message.substr(lastLine))) {
            return message.substr(0, lastLine);
        }
    }
    return message;
}

}  // namespace

bool BlueprintDebugValues::isPropagation(const LuaValue& error,
                                         const LuaValue& previous) {
    if (previous.isNil()) {
        return false;
    }
    auto* state = error.state();
    const lua_glue::StackGuard guard(state);
    error.push(state);
    previous.push(state);
    if (lua_rawequal(state, -2, -1)) {
        return true;
    }
    if (lua_type(state, -2) != LUA_TSTRING) {
        return false;
    }
    const auto message = stringBytes(state, -2);
    const bool truncated =
        message.size() == standard::CallbackErrorBufferSize - 1;
    if (!truncated && message.find(tracebackPrefix) == std::string_view::npos) {
        return false;
    }
    std::string rendered;
    std::string_view original;
    if (lua_type(state, -1) == LUA_TSTRING) {
        original = stringBytes(state, -1);
    } else {
        rendered = standard::luaErrorMessage(state, -1);
        original = rendered;
    }
    original = original.substr(0, original.find('\0'));
    if (truncated && original.starts_with(message)) {
        return true;
    }
    if (!message.starts_with(original)) {
        return false;
    }
    const auto suffix = message.substr(original.size());
    return suffix.starts_with(tracebackPrefix) ||
           (truncated && tracebackPrefix.starts_with(suffix));
}

std::string BlueprintDebugValues::errorMessage(const LuaValue& error,
                                               bool filtered) {
    auto* state = error.state();
    const lua_glue::StackGuard stack(state);
    error.push(state);
    if (lua_type(state, -1) == LUA_TSTRING) {
        constexpr std::size_t limit = 8192;
        auto message = stringBytes(state, -1);
        if (filtered) {
            message = withoutTraceback(message);
        }
        if (message.empty()) {
            return "<empty error>";
        }
        if (message.size() <= limit &&
            standard::unicode::isValidUtf8(message)) {
            return std::string(message);
        }
        return text(message, limit);
    }
    if (lua_istable(state, -1)) {
        Page::Preview preview;
        return preview.render(lua_glue::Read<Object>(state, -1));
    }
    return standard::luaErrorMessage(state, -1);
}

std::string BlueprintDebugValues::Page::Preview::render(const Object& value,
                                                        std::size_t depth) {
    if (!value.valid()) {
        return "nil";
    }
    if (--remaining < 0) {
        return std::string(Ellipsis);
    }
    lua_State* state = value.lua_state();
    const lua_glue::StackGuard guard(state);
    value.push(state);
    const int index = lua_gettop(state);
    switch (lua_type(state, index)) {
        case LUA_TNIL:
            return "nil";
        case LUA_TBOOLEAN:
            return lua_toboolean(state, index) ? "true" : "false";
        case LUA_TNUMBER:
            return lua_isinteger(state, index)
                       ? number(lua_tointeger(state, index))
                       : number(lua_tonumber(state, index));
        case LUA_TSTRING:
            return "\"" +
                   readString(state, index,
                              depth == 0 ? &expandable : nullptr) +
                   "\"";
        case LUA_TLIGHTUSERDATA:
            lua_pushstring(state,
                           standard::json_runtime::protocol::JSON_NULL_KEY);
            lua_rawget(state, LUA_REGISTRYINDEX);
            return lua_rawequal(state, index, -1) ? "null" : "<userdata>";
        case LUA_TTABLE:
        case LUA_TUSERDATA:
            break;
        default:
            return std::string("<") + luaL_typename(state, index) + ">";
    }
    const void* identity = lua_topointer(state, index);
    if (std::find(path.begin(), path.begin() + depth, identity) !=
        path.begin() + depth) {
        return "<cycle>";
    }
    if (depth >= path.size()) {
        return std::string(Ellipsis);
    }
    path[depth] = identity;
    if (lua_istable(state, index)) {
        std::string result = "{";
        lua_pushnil(state);
        int count = 0;
        while (lua_next(state, index)) {
            if (count++ != 0) {
                result += ", ";
            }
            if (count > static_cast<int>(MaxEntries) || remaining <= 0 ||
                result.size() >= MaxValue) {
                result += Ellipsis;
                break;
            }
            if (lua_type(state, -2) == LUA_TSTRING) {
                result += readString(state, -2);
            } else {
                result += render(lua_glue::Read<Object>(state, -2), depth + 1);
            }
            result += " = ";
            result += render(lua_glue::Read<Object>(state, -1), depth + 1);
            lua_pop(state, 1);
        }
        if (depth == 0) {
            expandable = count > 0;
        }
        return text(result + "}", MaxValue);
    }
    if (depth == 0 && isNative(value, "Actor")) {
        actor = true;
        expandable = true;
    }
    if (!lua_glue::NativeTypeTable(state, index).valid()) {
        return ownField(value, classes::protocol::NATIVE_OBJECTS_FIELD)
                       .is<Table>()
                   ? nativeSummary(value)
                   : "<userdata>";
    }
    const auto items = containers::readContainer(value, MaxEntries);
    using Kind = containers::ContainerContents::Kind;
    if (items.kind == Kind::None) {
        return nativeSummary(value);
    }
    if (depth == 0) {
        expandable = items.length > 0;
    }
    const bool dictionary = items.kind == Kind::Dict;
    std::string result = dictionary                 ? "dict{"
                         : items.kind == Kind::List ? "list["
                                                    : "tuple(";
    std::size_t count = 0;
    for (std::size_t i = 0;
         i < items.children.size() && remaining > 0 && result.size() < MaxValue;
         ++i) {
        if (count++ != 0) {
            result += ", ";
        }
        if (dictionary) {
            result += render(items.children[i++], depth + 1);
            result += " = ";
        }
        result += render(items.children[i], depth + 1);
    }
    if (count < items.length) {
        result += Ellipsis;
    }
    return text(result + (dictionary                 ? "}"
                          : items.kind == Kind::List ? "]"
                                                     : ")"),
                MaxValue);
}

int BlueprintDebugValues::Page::pushArray(lua_State* state) {
    if (!lua_checkstack(state, 64)) {
        throw std::runtime_error("Insufficient Lua stack for Blueprint values");
    }
    lua_newtable(state);
    const int array = lua_gettop(state);
    lua_pushstring(state,
                   standard::json_runtime::protocol::JSON_ARRAY_METATABLE_KEY);
    lua_rawget(state, LUA_REGISTRYINDEX);
    if (lua_istable(state, -1)) {
        lua_setmetatable(state, array);
    } else {
        lua_pop(state, 1);
    }
    return array;
}

std::string BlueprintDebugValues::Page::itemName(const Object& key) {
    return "[" + Preview{}.render(key) + "]";
}

bool BlueprintDebugValues::Page::full() const {
    return count >= (parent ? PageRows : MaxRows) ||
           remaining < 192 + 2 * (MaxValue + MaxText);
}

void BlueprintDebugValues::Page::append(const char* scope,
                                        const std::string& name,
                                        const std::string& summary, int node,
                                        int pin, lua_Integer reference,
                                        bool unevaluated) {
    const auto bytes = 192 + 2 * (name.size() + summary.size());
    remaining -= std::min(remaining, bytes);
    lua_createtable(state, 0, 6);
    lua_pushstring(state, scope);
    lua_setfield(state, -2, "scope");
    lua_pushlstring(state, name.data(), name.size());
    lua_setfield(state, -2, "name");
    lua_pushlstring(state, summary.data(), summary.size());
    lua_setfield(state, -2, "value");
    lua_pushinteger(state, node);
    lua_setfield(state, -2, "node");
    lua_pushinteger(state, pin);
    lua_setfield(state, -2, "pin");
    if (reference) {
        lua_pushinteger(state, reference);
        lua_setfield(state, -2, "reference");
    }
    if (unevaluated) {
        lua_pushboolean(state, true);
        lua_setfield(state, -2, "unevaluated");
    }
    lua_rawseti(state, array, ++count);
}

lua_Integer BlueprintDebugValues::Page::child(const Object& value,
                                              const void* identity) {
    const auto found = cursor.children.find(count);
    if (found != cursor.children.end()) {
        return found->second;
    }
    if (owner.references_.size() >= MaxReferences) {
        return 0;
    }
    const auto id = ++owner.serial_;
    auto& entry = owner.references_[id];
    entry.frame = frameId;
    entry.parent = parent;
    entry.target = keep(value);
    entry.identity = identity;
    entry.pages.try_emplace(0);
    cursor.children.emplace(count, id);
    return id;
}

void BlueprintDebugValues::Page::add(const char* scope, const std::string& name,
                                     const Object& value, int node, int pin) {
    std::string summary;
    lua_Integer reference{};
    try {
        Preview preview;
        summary = preview.render(value);
        if (preview.expandable) {
            const lua_glue::StackGuard stack(state);
            value.push(state);
            if (preview.actor && frame.filterInstances) {
                frame.actor.push(state);
                preview.expandable = lua_rawequal(state, -1, -2);
                lua_pop(state, 1);
            }
            const auto* identity = lua_topointer(state, -1);
            for (auto id = parent; id;) {
                const auto& ancestor = owner.references_.at(id);
                if (identity && ancestor.identity == identity) {
                    summary = "<cycle>";
                    preview.expandable = false;
                    break;
                }
                id = ancestor.parent;
            }
            if (preview.expandable) {
                reference = child(value, identity);
                if (!reference) {
                    summary += " …";
                }
            }
        }
    } catch (const std::runtime_error&) {
        summary = "<unavailable>";
    }
    append(scope, name, summary, node, pin, reference);
}

bool BlueprintDebugValues::Page::packed(const Table& values, const char* scope,
                                        int node, const Table& names) {
    if (!values.valid()) {
        return true;
    }
    const auto size = values.raw_get<Object>("n");
    if (!size.is<int>() || size.as<int>() < 0) {
        return true;
    }
    const auto length = static_cast<std::size_t>(size.as<int>());
    const auto totalField = values.raw_get<Object>("total");
    const auto total =
        totalField.is<int>() && totalField.as<int>() > 0
            ? std::max(length, static_cast<std::size_t>(totalField.as<int>()))
            : length;
    while (position.index < total) {
        if (full()) {
            return false;
        }
        const auto pin = static_cast<int>(position.index++);
        std::string name = number(pin);
        if (names.valid()) {
            const auto raw = names.raw_get<Object>(pin + 1);
            const lua_glue::PushGuard key(raw);
            name = readString(state, key.index());
        }
        if (position.index > length) {
            append(scope, name, std::string(Ellipsis), node, pin, 0, true);
        } else {
            add(scope, name, values.raw_get<Object>(pin + 1), node, pin);
        }
    }
    position.index = 0;
    return true;
}

bool BlueprintDebugValues::Page::nodeValues(const Table& nodes,
                                            const char* scope, int node) {
    if (node < 0 || !nodes.valid()) {
        return true;
    }
    const auto pack = nodes.raw_get<Object>(node);
    return !pack.is<Table>() || packed(pack.as<Table>(), scope, node);
}

bool BlueprintDebugValues::Page::pins(const Table& nodes, const char* scope,
                                      int current) {
    if (!nodes.valid()) {
        return true;
    }
    const lua_glue::StackGuard stack(state);
    nodes.push(state);
    const int table = lua_gettop(state);
    position.key.push(state);
    while (lua_next(state, table)) {
        if (++scanned > MaxScan) {
            return false;
        }
        if (lua_isinteger(state, -2) && lua_istable(state, -1)) {
            const auto id = lua_tointeger(state, -2);
            if (id >= 0 && id != current &&
                id <= std::numeric_limits<int>::max() &&
                !packed(lua_glue::Read<Table>(state, -1), scope,
                        static_cast<int>(id))) {
                return false;
            }
        }
        lua_pop(state, 1);
        position.key = LuaValue::fromStack(state, -1);
    }
    return true;
}

bool BlueprintDebugValues::Page::fields(const char* scope, const Object& source,
                                        bool rawTable) {
    if (!source.is<Table>() && source.get_type() != lua_glue::Type::Userdata) {
        return true;
    }
    const lua_glue::StackGuard stack(state);
    source.push(state);
    const int target = lua_gettop(state);
    if (lua_isuserdata(state, target)) {
        lua_getiuservalue(state, target, 1);
    }
    const int table = lua_gettop(state);
    position.key.push(state);
    for (;;) {
        const bool next =
            position.nils ? classes::nextExplicitNilField(state, target)
                          : lua_istable(state, table) && lua_next(state, table);
        if (!next) {
            if (position.nils || rawTable ||
                !ownField(source, "__class").is<Table>()) {
                return true;
            }
            position.nils = true;
            position.key = {};
            lua_pushnil(state);
            continue;
        }
        if (++scanned > MaxScan || full()) {
            return false;
        }
        if (rawTable) {
            add(scope, itemName(lua_glue::Read<Object>(state, -2)),
                lua_glue::Read<Object>(state, -1));
        } else if (lua_type(state, -2) == LUA_TSTRING &&
                   !lua_isfunction(state, -1)) {
            const std::string name = readString(state, -2);
            if (!name.empty() && !name.starts_with("__")) {
                add(scope, name, lua_glue::Read<Object>(state, -1));
            }
        }
        lua_pop(state, 1);
        position.key = LuaValue::fromStack(state, -1);
    }
}

bool BlueprintDebugValues::Page::native() {
    while (position.index < frame.native.size()) {
        if (full()) {
            return false;
        }
        const auto& item = frame.native[position.index++];
        add("attribute", item.first, object(state, item.second));
    }
    return true;
}

bool BlueprintDebugValues::Page::root() {
    const auto data = object(state, frame.trace).as<Table>();
    const auto node = data.raw_get<Object>("node");
    const int current = node.is<int>() ? node.as<int>() : -1;
    const Table inputs = childTable(data, "inputs");
    const Table outputs = childTable(data, "outputs");
    while (position.section != Section::End) {
        bool done = false;
        switch (position.section) {
            case Section::Input:
                done = nodeValues(inputs, "input", current);
                break;
            case Section::Output:
                done = nodeValues(outputs, "output", current);
                break;
            case Section::Parameters:
                done = packed(childTable(data, "args"), "parameter", -1,
                              childTable(data, "names"));
                break;
            case Section::Locals:
                done = fields("local", data.raw_get<Object>("locals"));
                break;
            case Section::Attributes:
                done = fields("attribute", data.raw_get<Object>("owner"));
                break;
            case Section::Native:
                done = native();
                break;
            case Section::Game:
                done = fields("game", object(state, frame.game));
                break;
            case Section::OtherInputs:
                done = pins(inputs, "input", current);
                break;
            case Section::OtherOutputs:
                done = pins(outputs, "output", current);
                break;
            case Section::End:
                return true;
        }
        if (!done) {
            return false;
        }
        const auto next =
            static_cast<Section>(static_cast<int>(position.section) + 1);
        position = {};
        position.section = next;
    }
    return true;
}

bool BlueprintDebugValues::Page::stringParts(const Object& target) {
    const lua_glue::PushGuard pushed(target);
    std::size_t length{};
    const char* data = lua_tolstring(state, pushed.index(), &length);
    while (position.index < length && !full()) {
        const auto start = position.index;
        const auto limit = start + std::min(length - start, (MaxValue - 2) / 4);
        auto end = limit;
        while (end < length && end > start &&
               (static_cast<unsigned char>(data[end]) & 0xc0) == 0x80) {
            --end;
        }
        if (end == start) {
            end = limit;
        }
        append("item", "[" + number(start + 1) + "–" + number(end) + "]",
               "\"" + text({data + start, end - start}, MaxValue) + "\"", -1,
               -1, 0);
        position.index = end;
    }
    return position.index == length;
}

bool BlueprintDebugValues::Page::contents(const LuaValue& value) {
    if (value.isNil()) {
        return root();
    }
    const Object target = object(state, value);
    if (target.get_type() == lua_glue::Type::String) {
        return stringParts(target);
    }
    if (target.get_type() == lua_glue::Type::Table) {
        return fields("item", target, true);
    }
    if (isNative(target, "Actor")) {
        return fields("item", target);
    }
    const auto items =
        containers::readContainer(target, PageRows, position.index);
    using Kind = containers::ContainerContents::Kind;
    if (items.kind == Kind::None) {
        throw std::invalid_argument("Unavailable Blueprint container");
    }
    for (std::size_t i = 0; i < items.children.size(); ++i) {
        std::string name = items.kind == Kind::Dict
                               ? itemName(items.children[i++])
                               : "[" + number(position.index + i + 1) + "]";
        add("item", name, items.children[i]);
    }
    position.index = items.next;
    return items.next == 0;
}

void registerBlueprintDebugReaders(lua_State* state, std::string_view module) {
    const lua_glue::StackGuard stack(state);
    if (lua_rawgetp(state, LUA_REGISTRYINDEX, &readersKey) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushvalue(state, -1);
        lua_rawsetp(state, LUA_REGISTRYINDEX, &readersKey);
    }
    const int readers = lua_gettop(state);
    if (module == "Engine") {
        const auto type = lua_glue::NativeTypeTable(state, "Actor");
        const auto getters =
            childTable(type, classes::protocol::CLASS_GETTERS_FIELD);
        for (const auto* name : actorFields) {
            remember(state, readers, getters, name);
        }
        remember(state, readers, type, "isDestroyed");
        remember(state, readers, childTable(type, "__classBaseMethods"),
                 "isDestroyed", "actorDestroyed");
        const auto character = lua_glue::NativeTypeTable(state, "Character");
        remember(state, readers, childTable(character, "__classBaseMethods"),
                 "isDestroyed", "characterDestroyed");
    } else if (module == "GlobalCore") {
        remember(state, readers,
                 lua_glue::NativeTypeTable(state, "SceneManager"), "getScene");
        const auto getters =
            childTable(lua_glue::NativeTypeTable(state, "GameplayEventData"),
                       classes::protocol::CLASS_GETTERS_FIELD);
        for (const auto* name : eventFields) {
            remember(state, readers, getters, name);
        }
    }
}

LuaValue blueprintDebugActor(const LuaValue& owner) {
    if (owner.type() != LUA_TUSERDATA) {
        return {};
    }
    auto* state = owner.state();
    const lua_glue::StackGuard stack(state);
    owner.push(state);
    const auto source = lua_glue::Read<Object>(state, -1);
    if (isNative(source, "Actor")) {
        return owner;
    }
    if (isNative(source, "GameplayEventData")) {
        const auto target = nativeRead(state, "target", &source);
        if (isNative(target, "Actor")) {
            target.push(state);
            return LuaValue::fromStack(state, -1);
        }
    }
    return {};
}

bool blueprintDebugActorDestroyed(const LuaValue& actor) {
    if (actor.type() != LUA_TUSERDATA) {
        return false;
    }
    auto* state = actor.state();
    const lua_glue::StackGuard stack(state);
    actor.push(state);
    const auto source = lua_glue::Read<Object>(state, -1);
    if (!isNative(source, "Actor")) {
        return false;
    }
    const bool native = lua_glue::NativeTypeTable(state, -1).valid();
    const auto* reader = native                          ? "isDestroyed"
                         : isNative(source, "Character") ? "characterDestroyed"
                                                         : "actorDestroyed";
    const auto destroyed = nativeRead(state, reader, &source);
    return destroyed.is<bool>() && destroyed.as<bool>();
}

LuaValue BlueprintDebugValues::capture(const LuaValue& trace,
                                       std::size_t& remainingBytes,
                                       bool filterInstances) {
    auto* state = trace.state();
    const lua_glue::StackGuard stack(state);
    const auto frameId = trace.rawGet("id").integer();
    Frame& frame = frames_[frameId];
    if (!frame.rows.isNil()) {
        remainingBytes -= std::min(remainingBytes, frame.bytes);
        return frame.rows;
    }
    frame = {};
    frame.trace = trace;
    frame.filterInstances = filterInstances;
    const auto source = object(state, trace.rawGet("owner"));
    const auto read = [&](const auto& keys) {
        for (const auto* name : keys) {
            const auto value = nativeRead(state, name, &source);
            if (value.get_type() != lua_glue::Type::None) {
                frame.native.emplace_back(name, keep(value));
            }
            if (filterInstances && std::string_view(name) == "target") {
                frame.actor = keep(value);
            }
        }
    };
    if (isNative(source, "Actor")) {
        frame.actor = keep(source);
        read(actorFields);
    } else if (isNative(source, "GameplayEventData")) {
        read(eventFields);
    }
    const auto scene = nativeRead(state, "getScene");
    if (scene.valid()) {
        frame.game = keep(ownField(ownField(scene, "inst"), "_variables"));
    }
    const auto budget = remainingBytes;
    Cursor first;
    Page page{*this, frameId, frame, 0, first, remainingBytes};
    if (!page.root()) {
        const auto reference = ++serial_;
        Reference& root = references_[reference];
        root.frame = frameId;
        root.pages[0].start = std::move(page.position);
        page.append("more", "…", "…", -1, -1, reference);
    }
    frame.rows = LuaValue::fromStack(state, page.array);
    frame.bytes = budget - remainingBytes;
    return frame.rows;
}

LuaValue BlueprintDebugValues::expand(lua_Integer frameId,
                                      lua_Integer reference,
                                      lua_Integer cursor) {
    const auto found = references_.find(reference);
    if (found == references_.end() || found->second.frame != frameId) {
        throw std::invalid_argument("Invalid Blueprint value reference");
    }
    Reference& target = found->second;
    const auto pageIt = target.pages.find(cursor);
    if (pageIt == target.pages.end()) {
        throw std::invalid_argument("Invalid Blueprint value cursor");
    }
    Frame& frame = frames_.at(frameId);
    auto* state = frame.trace.state();
    const lua_glue::StackGuard stack(state);
    auto response = LuaValue::table(state);
    Cursor& start = pageIt->second;
    std::size_t remaining = PageRows * (192 + 2 * (MaxValue * 2 + 4));
    Page page{*this, frameId, frame, reference, start, remaining};
    if (!page.contents(target.target)) {
        if (!start.next) {
            start.next = ++serial_;
            target.pages[start.next].start = std::move(page.position);
        }
        response.set("next", start.next);
    }
    response.set("values", LuaValue::fromStack(state, page.array));
    response.set("success", true);
    return response;
}

void BlueprintDebugValues::clear() noexcept {
    references_.clear();
    frames_.clear();
}

}  // namespace ludork::live_debug
