#pragma once

#include <Cast.hpp>
#include <LudorkRuntimeBinding/ValueTraits.hpp>
#include <Runtime/StrictFunction.hpp>
#include <cmath>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lua.h>
}

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace ludork::runtime::binding {

template <typename T>
struct TableValueTraits {
    static constexpr bool enabled = false;
};

template <typename T>
struct StdFunctionTraits {
    static constexpr bool enabled = false;
};

template <typename Signature>
struct StdFunctionTraits<std::function<Signature>> {
    static constexpr bool enabled = true;
    using FunctionSignature = Signature;
    static constexpr bool strict = false;
};

template <typename Signature>
struct StdFunctionTraits<ludork::runtime::StrictFunction<Signature>> {
    static constexpr bool enabled = true;
    static constexpr bool strict = true;
    using FunctionSignature = Signature;
};

template <typename T>
using LuaValueType = std::remove_cv_t<std::remove_reference_t<T>>;

template <typename T>
struct IsVector : std::false_type {};

template <typename T, typename Allocator>
struct IsVector<std::vector<T, Allocator>> : std::true_type {};

template <typename T>
struct IsArray : std::false_type {};

template <typename T, std::size_t Size>
struct IsArray<std::array<T, Size>> : std::true_type {};

template <typename T>
struct IsPair : std::false_type {};

template <typename First, typename Second>
struct IsPair<std::pair<First, Second>> : std::true_type {};

template <typename T>
struct IsTuple : std::false_type {};

template <typename... Values>
struct IsTuple<std::tuple<Values...>> : std::true_type {};

template <typename T>
struct IsMap : std::false_type {};

template <typename Key, typename Value, typename Compare, typename Allocator>
struct IsMap<std::map<Key, Value, Compare, Allocator>> : std::true_type {};

template <typename Key, typename Value, typename Hash, typename Equal,
          typename Allocator>
struct IsMap<std::unordered_map<Key, Value, Hash, Equal, Allocator>>
    : std::true_type {};

template <typename T>
struct IsOptional : std::false_type {};

template <typename T>
struct IsOptional<std::optional<T>> : std::true_type {};

template <typename T>
struct IsSharedPointer : std::false_type {};

template <typename T>
struct IsSharedPointer<std::shared_ptr<T>> : std::true_type {
    using Element = T;
};

template <typename T>
struct IsOpaqueIdentityPointer : std::false_type {};

template <typename T>
struct IsOpaqueIdentityPointer<std::shared_ptr<T>>
    : std::bool_constant<OpaqueIdentityTraits<T>::enabled> {};

template <typename T>
struct IsVariant : std::false_type {};

template <typename... T>
struct IsVariant<std::variant<T...>> : std::true_type {};

template <typename T>
inline constexpr bool IsOptionalValue = IsOptional<LuaValueType<T>>::value;

template <typename T>
inline constexpr bool IsDynamicValue =
    DynamicValueTraits<LuaValueType<T>>::enabled;

template <typename T>
inline constexpr bool IsPureDataValue =
    PureDataValueTraits<LuaValueType<T>>::enabled;

template <typename T>
struct AcceptsNilValue
    : std::bool_constant<IsOptionalValue<T> || IsDynamicValue<T> ||
                         IsPureDataValue<T> ||
                         std::is_same_v<LuaValueType<T>, std::monostate>> {};

template <typename... T>
struct AcceptsNilValue<std::variant<T...>>
    : std::bool_constant<(AcceptsNilValue<T>::value || ...)> {};

template <typename Data>
bool canReadPureDataValue(const lua_glue::Object& value);
template <typename Data>
Data readPureDataValue(const lua_glue::Object& value);
template <typename Data>
lua_glue::Object writePureDataValue(lua_glue::StateView lua, const Data& value);

template <typename T>
inline constexpr bool IsTableValue = TableValueTraits<LuaValueType<T>>::enabled;

template <typename T>
inline constexpr bool IsStdFunction =
    StdFunctionTraits<LuaValueType<T>>::enabled;

template <typename DynamicValue>
bool canReadDynamicValue(const lua_glue::Object& value);

template <typename DynamicValue>
DynamicValue readDynamicValue(const lua_glue::Object& value);

template <typename DynamicValue>
lua_glue::Object writeDynamicValue(lua_glue::StateView lua,
                                   const DynamicValue& value);

template <typename Native>
bool tryReadNativeValue(const lua_glue::Object& value, Native& result);

template <typename Pointer>
Pointer readOpaqueIdentity(const lua_glue::Object& value);

template <typename Pointer>
lua_glue::Object writeOpaqueIdentity(lua_glue::StateView lua,
                                     const Pointer& value);

template <typename Pointer>
Pointer readSharedPointer(const lua_glue::Object& value);

template <typename Pointer>
bool tryReadPointer(const lua_glue::Object& value, Pointer& result);

template <typename Pointer>
Pointer readPointer(const lua_glue::Object& value);

lua_glue::Object nativePointerOwner(lua_glue::StateView lua,
                                    const void* pointer);

int pushNativePointerOwnerTable(lua_glue::StateView lua);

bool pushNativePointerOwnerFromTable(lua_State* state, int tableIndex,
                                     const void* pointer);

template <typename T, typename... Bases>
lua_glue::Object writeOwningLuaObject(lua_glue::StateView lua,
                                      const std::shared_ptr<T>& value);

bool tryWriteDynamicNativeObject(lua_glue::StateView lua,
                                 std::string_view dynamicType,
                                 std::string_view sourceType,
                                 const std::shared_ptr<void>& owner,
                                 lua_glue::Object& result);

template <typename Signature>
std::function<Signature> functionFromLua(const lua_glue::Object& value);

template <typename Signature>
lua_glue::Object functionToLua(lua_glue::StateView lua,
                               const std::function<Signature>& value);

template <typename Signature>
ludork::runtime::StrictFunction<Signature> strictFunctionFromLua(
    const lua_glue::Object& value);

template <typename Signature>
lua_glue::Object strictFunctionToLua(
    lua_glue::StateView lua,
    const ludork::runtime::StrictFunction<Signature>& value);

inline bool isNil(const lua_glue::Object& value) {
    return !value.valid() || value.get_type() == lua_glue::Type::None ||
           value.get_type() == lua_glue::Type::Nil;
}

inline bool trySequenceLength(const lua_glue::Table& value,
                              std::size_t& length) {
    const lua_glue::Object rawLength = value.raw_get<lua_glue::Object>("n");
    if (isNil(rawLength)) {
        length = value.size();
        return true;
    }
    if (!rawLength.is<std::size_t>()) {
        return false;
    }
    length = rawLength.as<std::size_t>();
    return true;
}

inline bool tryReadLuaTable(const lua_glue::Object& value,
                            lua_glue::Table& table) {
    if (value.get_type() != lua_glue::Type::Table) {
        return false;
    }
    table = value.as<lua_glue::Table>();
    return true;
}

inline lua_glue::Table readLuaTable(const lua_glue::Object& value,
                                    std::string_view error) {
    lua_glue::Table table;
    if (!tryReadLuaTable(value, table)) {
        throw std::invalid_argument(std::string(error));
    }
    return table;
}

inline bool tryReadSequenceTable(
    const lua_glue::Object& value, lua_glue::Table& table, std::size_t& length,
    std::optional<std::size_t> fixedLength = std::nullopt) {
    return tryReadLuaTable(value, table) && trySequenceLength(table, length) &&
           (!fixedLength.has_value() || length == *fixedLength);
}

inline lua_glue::Table readSequenceTable(
    const lua_glue::Object& value, std::size_t& length,
    std::optional<std::size_t> fixedLength = std::nullopt,
    std::string_view tableError = "expected a Lua sequence table",
    std::string_view lengthError =
        "Lua sequence n must be a non-negative integer",
    std::string_view sizeError =
        "Lua sequence length does not match the fixed C++ size") {
    const lua_glue::Table table = readLuaTable(value, tableError);
    if (!trySequenceLength(table, length)) {
        throw std::invalid_argument(std::string(lengthError));
    }
    if (fixedLength.has_value() && length != *fixedLength) {
        throw std::invalid_argument(std::string(sizeError));
    }
    return table;
}

template <typename T>
bool canReadLuaValue(const lua_glue::Object& value);

template <typename T>
T readLuaValue(const lua_glue::Object& value);

template <typename T>
lua_glue::Object writeLuaValue(lua_glue::StateView lua, const T& value);

template <typename Return, typename... Arguments>
Return callPushedLuaFunction(lua_State* state, Arguments&&... arguments);

template <typename T, bool AllowNil = false>
class LuaArgument {
public:
    explicit LuaArgument(lua_glue::Object value) : value_(std::move(value)) {}

    [[nodiscard]] T value() const {
        return readLuaValue<T>(value_);
    }
    [[nodiscard]] const lua_glue::Object& object() const {
        return value_;
    }

private:
    lua_glue::Object value_;
};

inline bool luaIntegerValue(const lua_glue::Object& value,
                            std::int64_t& result) {
    lua_State* state = value.lua_state();
    value.push();
    const bool isInteger = lua_isinteger(state, -1) != 0;
    if (isInteger) {
        result = static_cast<std::int64_t>(lua_tointeger(state, -1));
    }
    lua_pop(state, 1);
    return isInteger;
}

template <typename Values>
lua_glue::MultipleResults writeLuaReturns(lua_glue::StateView lua,
                                          const Values& values) {
    return std::apply(
        [lua](const auto&... items) {
            return lua_glue::MultipleResults{writeLuaValue(lua, items)...};
        },
        values);
}

// Raw array slots are read under one VM scope. Scalars and empty
// optional cells need no registry reference, including in nested grids.
template <typename Item>
struct DirectSequenceItem
    : std::bool_constant<std::is_integral_v<Item> ||
                         std::is_same_v<Item, std::string>> {};

template <typename Item>
struct DirectSequenceItem<std::optional<Item>> : DirectSequenceItem<Item> {};

template <typename Visit>
bool visitSequence(const lua_glue::Table& table, std::size_t length,
                   Visit visit) {
    lua_State* state = table.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 6)) {
        throw std::runtime_error(
            "Sequence conversion requires an active Lua stack");
    }
    const lua_glue::StackGuard stack(state);
    table.push(state);
    const int source = lua_gettop(state);
    for (std::size_t i = 1; i <= length; ++i) {
        lua_rawgeti(state, source, static_cast<lua_Integer>(i));
        if (!visit(state, i)) {
            return false;
        }
        lua_settop(state, source);
    }
    return true;
}

template <typename Sequence>
bool canReadSequence(const lua_glue::Object& value,
                     std::optional<std::size_t> fixedLength = std::nullopt) {
    lua_glue::Table table;
    std::size_t length = 0;
    if (!tryReadSequenceTable(value, table, length, fixedLength)) {
        return false;
    }
    using Item = typename Sequence::value_type;
    return visitSequence(table, length, [](lua_State* state, std::size_t) {
        if (lua_isnil(state, -1)) {
            return AcceptsNilValue<Item>::value;
        }
        if constexpr (DirectSequenceItem<Item>::value) {
            return lua_glue::Check<Item>(state, -1);
        } else {
            return canReadLuaValue<Item>(lua_glue::Object(state, -1));
        }
    });
}

template <typename Map>
bool canReadMap(const lua_glue::Object& value) {
    lua_glue::Table table;
    if (!tryReadLuaTable(value, table)) {
        return false;
    }
    using Key = typename Map::key_type;
    using Value = typename Map::mapped_type;
    for (const auto& entry : table) {
        const lua_glue::Object key = entry.first;
        const lua_glue::Object item = entry.second;
        if (!canReadLuaValue<Key>(key)) {
            return false;
        }
        if (isNil(item)) {
            if constexpr (!IsOptionalValue<Value>) {
                return false;
            }
            continue;
        }
        if (!canReadLuaValue<Value>(item)) {
            return false;
        }
    }
    return true;
}

template <typename T>
bool exactVariantAlternative(const lua_glue::Object& value) {
    using Value = LuaValueType<T>;
    if constexpr (std::is_same_v<Value, std::monostate>) {
        return isNil(value);
    } else if constexpr (std::is_integral_v<Value> &&
                         !std::is_same_v<Value, bool>) {
        if (value.get_type() != lua_glue::Type::Number) {
            return false;
        }
        auto pushed = lua_glue::PushGuard(value);
        return lua_isinteger(value.lua_state(), pushed.index()) != 0;
    } else if constexpr (std::is_floating_point_v<Value>) {
        if (value.get_type() != lua_glue::Type::Number) {
            return false;
        }
        auto pushed = lua_glue::PushGuard(value);
        return lua_isinteger(value.lua_state(), pushed.index()) == 0;
    } else if constexpr (std::is_same_v<Value, bool>) {
        return value.get_type() == lua_glue::Type::Boolean;
    } else if constexpr (std::is_same_v<Value, std::string>) {
        return value.get_type() == lua_glue::Type::String;
    } else if constexpr (IsStdFunction<Value>) {
        return value.get_type() == lua_glue::Type::Function;
    } else if constexpr (IsDynamicValue<Value> || IsPureDataValue<Value>) {
        return false;
    } else if constexpr (IsOptionalValue<Value>) {
        return isNil(value) ||
               exactVariantAlternative<typename Value::value_type>(value);
    } else if constexpr (IsTableValue<Value>) {
        return value.get_type() == lua_glue::Type::Userdata &&
               canReadLuaValue<Value>(value);
    } else {
        return canReadLuaValue<Value>(value);
    }
}

template <typename T>
bool compatibleVariantAlternative(const lua_glue::Object& value, bool exact) {
    using Value = LuaValueType<T>;
    if (exact) {
        return exactVariantAlternative<Value>(value);
    }
    if constexpr (IsOptionalValue<Value>) {
        return isNil(value) ||
               compatibleVariantAlternative<typename Value::value_type>(value,
                                                                        false);
    } else if constexpr (std::is_floating_point_v<Value>) {
        return value.get_type() == lua_glue::Type::Number;
    } else if constexpr (std::is_arithmetic_v<Value> ||
                         std::is_same_v<Value, std::string>) {
        return exactVariantAlternative<Value>(value);
    } else {
        return true;
    }
}

template <typename Variant, std::size_t Index>
std::optional<std::size_t> variantAlternative(const lua_glue::Object& value,
                                              bool exact) {
    if constexpr (Index == 0) {
        return std::nullopt;
    } else {
        using Alternative = std::variant_alternative_t<Index - 1, Variant>;
        if (compatibleVariantAlternative<Alternative>(value, exact) &&
            canReadLuaValue<Alternative>(value)) {
            return Index - 1;
        }
        return variantAlternative<Variant, Index - 1>(value, exact);
    }
}

template <typename Variant, std::size_t Index>
bool canReadVariant(const lua_glue::Object& value) {
    return variantAlternative<Variant, Index>(value, true).has_value() ||
           variantAlternative<Variant, Index>(value, false).has_value();
}

template <typename Tuple, std::size_t... Index>
bool canReadTuple(const lua_glue::Table& table, std::index_sequence<Index...>) {
    return (canReadLuaValue<std::tuple_element_t<Index, Tuple>>(
                table.raw_get<lua_glue::Object>(Index + 1)) &&
            ...);
}

template <typename T>
bool canReadLuaValue(const lua_glue::Object& value) {
    using Value = LuaValueType<T>;
    if constexpr (IsPureDataValue<Value>) {
        return canReadPureDataValue<Value>(value);
    } else if constexpr (std::is_same_v<Value, std::monostate>) {
        return isNil(value);
    } else if constexpr (IsDynamicValue<Value>) {
        return canReadDynamicValue<Value>(value);
    } else if constexpr (IsTableValue<Value>) {
        return TableValueTraits<Value>::canRead(value);
    } else if constexpr (IsOpaqueIdentityPointer<Value>::value) {
        return value.valid();
    } else if constexpr (IsSharedPointer<Value>::value) {
        if (isNil(value)) {
            return true;
        }
        Value pointer;
        return tryReadNativeValue(value, pointer);
    } else if constexpr (std::is_pointer_v<Value>) {
        Value pointer = nullptr;
        return tryReadPointer(value, pointer);
    } else if constexpr (IsStdFunction<Value>) {
        return isNil(value) || value.is<lua_glue::Function>();
    } else if constexpr (IsVector<Value>::value) {
        return canReadSequence<Value>(value);
    } else if constexpr (IsArray<Value>::value) {
        return canReadSequence<Value>(value, std::tuple_size_v<Value>);
    } else if constexpr (IsPair<Value>::value) {
        lua_glue::Table table;
        std::size_t length = 0;
        if (!tryReadSequenceTable(value, table, length, 2)) {
            return false;
        }
        return canReadLuaValue<typename Value::first_type>(
                   table.raw_get<lua_glue::Object>(1)) &&
               canReadLuaValue<typename Value::second_type>(
                   table.raw_get<lua_glue::Object>(2));
    } else if constexpr (IsTuple<Value>::value) {
        lua_glue::Table table;
        std::size_t length = 0;
        if (!tryReadSequenceTable(value, table, length,
                                  std::tuple_size_v<Value>)) {
            return false;
        }
        return canReadTuple<Value>(
            table, std::make_index_sequence<std::tuple_size_v<Value>>{});
    } else if constexpr (IsMap<Value>::value) {
        return canReadMap<Value>(value);
    } else if constexpr (IsOptional<Value>::value) {
        return isNil(value) ||
               canReadLuaValue<typename Value::value_type>(value);
    } else if constexpr (IsVariant<Value>::value) {
        return canReadVariant<Value, std::variant_size_v<Value>>(value);
    } else if constexpr (std::is_same_v<Value, lua_glue::Object>) {
        return value.valid();
    } else if constexpr (std::is_same_v<Value, lua_glue::Table>) {
        return (value.get_type() == lua_glue::Type::Table);
    } else if constexpr (std::is_enum_v<Value>) {
        return canReadLuaValue<std::underlying_type_t<Value>>(value);
    } else if constexpr ((std::is_integral_v<Value> &&
                          !std::is_same_v<Value, bool>)) {
        return value.is<Value>();
    } else if constexpr (std::is_floating_point_v<Value>) {
        if (value.get_type() != lua_glue::Type::Number) {
            return false;
        }
        const double number = value.as<double>();
        return std::isfinite(number) &&
               number >= std::numeric_limits<Value>::lowest() &&
               number <= std::numeric_limits<Value>::max();
    } else {
        return value.is<Value>();
    }
}

template <typename Sequence>
Sequence readSequence(const lua_glue::Object& value,
                      std::optional<std::size_t> fixedLength = std::nullopt) {
    std::size_t length = 0;
    const lua_glue::Table table = readSequenceTable(value, length, fixedLength);
    Sequence result{};
    if constexpr (IsVector<Sequence>::value) {
        result.reserve(length);
    }
    using Item = typename Sequence::value_type;
    const auto readItem = [](lua_State* state) -> Item {
        if constexpr (IsOptionalValue<Item>) {
            if (lua_isnil(state, -1)) {
                return std::nullopt;
            }
        }
        if constexpr (DirectSequenceItem<Item>::value) {
            if (lua_glue::Check<Item>(state, -1)) {
                return lua_glue::Read<Item>(state, -1);
            }
        }
        return readLuaValue<Item>(lua_glue::Object(state, -1));
    };
    visitSequence(table, length, [&](lua_State* state, std::size_t index) {
        if (lua_isnil(state, -1) && !AcceptsNilValue<Item>::value) {
            throw std::invalid_argument("Lua sequence contains nil at index " +
                                        std::to_string(index));
        }
        try {
            if constexpr (IsVector<Sequence>::value) {
                result.push_back(readItem(state));
            } else {
                result[index - 1] = readItem(state);
            }
        } catch (const std::exception& error) {
            throw std::invalid_argument("Lua sequence element at index " +
                                        std::to_string(index) + ": " +
                                        error.what());
        }
        return true;
    });
    return result;
}

template <typename Map>
Map readMap(const lua_glue::Object& value) {
    const lua_glue::Table table =
        readLuaTable(value, "expected a Lua map table");
    Map result;
    using Key = typename Map::key_type;
    using Item = typename Map::mapped_type;
    for (const auto& entry : table) {
        const lua_glue::Object key = entry.first;
        const lua_glue::Object item = entry.second;
        if (isNil(item) && !IsOptionalValue<Item>) {
            throw std::invalid_argument("Lua map contains a nil value");
        }
        result.emplace(readLuaValue<Key>(key), readLuaValue<Item>(item));
    }
    return result;
}

template <typename Variant, std::size_t Index>
Variant readVariantAt(const lua_glue::Object& value, std::size_t selected) {
    if constexpr (Index == 0) {
        throw std::invalid_argument(
            "Lua value does not match any variant alternative");
    } else {
        if (selected == Index - 1) {
            using Alternative = std::variant_alternative_t<Index - 1, Variant>;
            return Variant(std::in_place_index<Index - 1>,
                           readLuaValue<Alternative>(value));
        }
        return readVariantAt<Variant, Index - 1>(value, selected);
    }
}

template <typename Variant, std::size_t Index>
Variant readVariant(const lua_glue::Object& value) {
    std::optional<std::size_t> selected =
        variantAlternative<Variant, Index>(value, true);
    if (!selected) {
        selected = variantAlternative<Variant, Index>(value, false);
    }
    if (!selected) {
        throw std::invalid_argument(
            "Lua value does not match any variant alternative");
    }
    return readVariantAt<Variant, Index>(value, *selected);
}

template <typename Tuple, std::size_t... Index>
Tuple readTuple(const lua_glue::Table& table, std::index_sequence<Index...>) {
    return Tuple{readLuaValue<std::tuple_element_t<Index, Tuple>>(
        table.raw_get<lua_glue::Object>(Index + 1))...};
}

template <typename T>
T readLuaValue(const lua_glue::Object& value) {
    using Value = LuaValueType<T>;
    if constexpr (IsPureDataValue<Value>) {
        return readPureDataValue<Value>(value);
    } else if constexpr (std::is_same_v<Value, std::monostate>) {
        if (!isNil(value)) {
            throw std::invalid_argument("expected nil");
        }
        return {};
    } else if constexpr (IsDynamicValue<Value>) {
        return readDynamicValue<Value>(value);
    } else if constexpr (IsTableValue<Value>) {
        return TableValueTraits<Value>::read(value);
    } else if constexpr (IsOpaqueIdentityPointer<Value>::value) {
        return readOpaqueIdentity<Value>(value);
    } else if constexpr (IsSharedPointer<Value>::value) {
        return readSharedPointer<Value>(value);
    } else if constexpr (std::is_pointer_v<Value>) {
        return readPointer<Value>(value);
    } else if constexpr (IsStdFunction<Value>) {
        using Signature = typename StdFunctionTraits<Value>::FunctionSignature;
        if constexpr (StdFunctionTraits<Value>::strict) {
            return strictFunctionFromLua<Signature>(value);
        } else {
            return functionFromLua<Signature>(value);
        }
    } else if constexpr (IsVector<Value>::value) {
        return readSequence<Value>(value);
    } else if constexpr (IsArray<Value>::value) {
        return readSequence<Value>(value, std::tuple_size_v<Value>);
    } else if constexpr (IsPair<Value>::value) {
        std::size_t length = 0;
        const lua_glue::Table table = readSequenceTable(
            value, length, 2, "expected a two-element Lua table",
            "Lua pair table must contain exactly two values",
            "Lua pair table must contain exactly two values");
        auto first = [&table]() {
            try {
                return readLuaValue<typename Value::first_type>(
                    table.raw_get<lua_glue::Object>(1));
            } catch (const std::exception& error) {
                throw std::invalid_argument("Lua pair element at index 1: " +
                                            std::string(error.what()));
            }
        }();
        auto second = [&table]() {
            try {
                return readLuaValue<typename Value::second_type>(
                    table.raw_get<lua_glue::Object>(2));
            } catch (const std::exception& error) {
                throw std::invalid_argument("Lua pair element at index 2: " +
                                            std::string(error.what()));
            }
        }();
        return Value(std::move(first), std::move(second));
    } else if constexpr (IsTuple<Value>::value) {
        std::size_t length = 0;
        const lua_glue::Table table = readSequenceTable(
            value, length, std::tuple_size_v<Value>,
            "expected a Lua tuple table",
            "Lua tuple length does not match the fixed C++ size",
            "Lua tuple length does not match the fixed C++ size");
        return readTuple<Value>(
            table, std::make_index_sequence<std::tuple_size_v<Value>>{});
    } else if constexpr (IsMap<Value>::value) {
        return readMap<Value>(value);
    } else if constexpr (IsOptional<Value>::value) {
        if (isNil(value)) {
            return std::nullopt;
        }
        return Value(readLuaValue<typename Value::value_type>(value));
    } else if constexpr (IsVariant<Value>::value) {
        return readVariant<Value, std::variant_size_v<Value>>(value);
    } else if constexpr (std::is_same_v<Value, lua_glue::Object>) {
        return value;
    } else if constexpr (std::is_enum_v<Value>) {
        return static_cast<Value>(
            readLuaValue<std::underlying_type_t<Value>>(value));
    } else {
        if (!canReadLuaValue<Value>(value)) {
            throw std::invalid_argument(
                "Lua value is not compatible with the requested native type");
        }
        return value.as<Value>();
    }
}

template <typename Sequence>
lua_glue::Object writeSequence(lua_glue::StateView lua, const Sequence& value) {
    lua_State* state = lua.lua_state();
    const int stackTop = lua_gettop(state);
    struct StackRestore {
        lua_State* state;
        int top;

        ~StackRestore() noexcept {
            lua_settop(state, top);
        }
    } stackRestore{state, stackTop};
    using Item = typename Sequence::value_type;
    constexpr bool NativeOwnerItem =
        (IsSharedPointer<Item>::value &&
         !IsOpaqueIdentityPointer<Item>::value) ||
        (std::is_pointer_v<Item> &&
         std::is_object_v<std::remove_pointer_t<Item>>);
    constexpr bool StoresLength = AcceptsNilValue<Item>::value;
    lua_createtable(state, static_cast<int>(value.size()),
                    StoresLength ? 1 : 0);
    const int tableIndex = lua_absindex(state, -1);
    if constexpr (AcceptsNilValue<Item>::value) {
        lua_pushliteral(state, "n");
        lua_pushinteger(state, static_cast<lua_Integer>(value.size()));
        lua_rawset(state, tableIndex);
    }
    int ownerTableIndex = 0;
    if constexpr (NativeOwnerItem) {
        ownerTableIndex = pushNativePointerOwnerTable(lua);
    }
    std::size_t index = 1;
    for (const auto& item : value) {
        bool pushed = false;
        if constexpr (NativeOwnerItem) {
            const void* pointer = nullptr;
            if constexpr (IsSharedPointer<Item>::value) {
                pointer = item.get();
            } else {
                pointer = item;
            }
            pushed = pushNativePointerOwnerFromTable(state, ownerTableIndex,
                                                     pointer);
        }
        lua_glue::Object output;
        if constexpr (std::is_same_v<Item, bool>) {
            const bool converted = static_cast<bool>(item);
            output = writeLuaValue(lua, converted);
        } else if (!pushed) {
            output = writeLuaValue(lua, item);
        }
        if (!pushed && !isNil(output)) {
            output.push(state);
            pushed = true;
        }
        if (pushed) {
            lua_rawseti(state, tableIndex, static_cast<lua_Integer>(index));
        }
        ++index;
    }
    lua_glue::Object result =
        lua_glue::Read<lua_glue::Object>(state, tableIndex);
    return result;
}

template <typename Map>
lua_glue::Object writeMap(lua_glue::StateView lua, const Map& value) {
    lua_glue::Table table = lua.create_table(0, static_cast<int>(value.size()));
    for (const auto& entry : value) {
        const lua_glue::Object key = writeLuaValue(lua, entry.first);
        const lua_glue::Object item = writeLuaValue(lua, entry.second);
        if (!isNil(item)) {
            table.raw_set(key, item);
        }
    }
    return lua_glue::MakeObject(lua, table);
}

template <typename Tuple, std::size_t... Index>
lua_glue::Object writeTuple(lua_glue::StateView lua, const Tuple& value,
                            std::index_sequence<Index...>) {
    lua_glue::Table table =
        lua.create_table(static_cast<int>(sizeof...(Index)), 1);
    table.raw_set("n", sizeof...(Index));
    ((table.raw_set(Index + 1, writeLuaValue(lua, std::get<Index>(value)))),
     ...);
    return lua_glue::MakeObject(lua, table);
}

template <typename T>
lua_glue::Object writeLuaValue(lua_glue::StateView lua, const T& value) {
    using Value = LuaValueType<T>;
    if constexpr (IsPureDataValue<Value>) {
        return writePureDataValue(lua, value);
    } else if constexpr (std::is_same_v<Value, std::monostate>) {
        return lua_glue::MakeObject(lua, lua_glue::nil);
    } else if constexpr (IsDynamicValue<Value>) {
        return writeDynamicValue(lua, value);
    } else if constexpr (IsTableValue<Value>) {
        return TableValueTraits<Value>::write(lua, value);
    } else if constexpr (IsOpaqueIdentityPointer<Value>::value) {
        return writeOpaqueIdentity(lua, value);
    } else if constexpr (IsStdFunction<Value>) {
        using Signature = typename StdFunctionTraits<Value>::FunctionSignature;
        if constexpr (StdFunctionTraits<Value>::strict) {
            return strictFunctionToLua<Signature>(lua, value);
        } else {
            return functionToLua<Signature>(lua, value);
        }
    } else if constexpr (IsVector<Value>::value || IsArray<Value>::value) {
        return writeSequence(lua, value);
    } else if constexpr (IsPair<Value>::value) {
        lua_glue::Table table = lua.create_table(2, 0);
        table.raw_set("n", 2);
        table.raw_set(1, writeLuaValue(lua, value.first));
        table.raw_set(2, writeLuaValue(lua, value.second));
        return lua_glue::MakeObject(lua, table);
    } else if constexpr (IsTuple<Value>::value) {
        return writeTuple(lua, value,
                          std::make_index_sequence<std::tuple_size_v<Value>>{});
    } else if constexpr (IsMap<Value>::value) {
        return writeMap(lua, value);
    } else if constexpr (IsOptional<Value>::value) {
        if (!value.has_value()) {
            return lua_glue::MakeObject(lua, lua_glue::nil);
        }
        return writeLuaValue(lua, *value);
    } else if constexpr (IsVariant<Value>::value) {
        return std::visit(
            [lua](const auto& item) {
                return writeLuaValue(lua, item);
            },
            value);
    } else if constexpr (std::is_same_v<Value, lua_glue::Object>) {
        return value;
    } else if constexpr (std::is_enum_v<Value>) {
        return writeLuaValue(lua,
                             static_cast<std::underlying_type_t<Value>>(value));
    } else if constexpr (IsSharedPointer<Value>::value) {
        if (!value) {
            return lua_glue::MakeObject(lua, lua_glue::nil);
        }
        const lua_glue::Object owner = nativePointerOwner(lua, value.get());
        if (!isNil(owner)) {
            return owner;
        }
        using Element = typename IsSharedPointer<Value>::Element;
        if constexpr (ludork::detail::RegisteredCastType<Element> &&
                      !std::is_const_v<Element>) {
            const std::shared_ptr<void> dynamicOwner(value, value.get());
            lua_glue::Object dynamicValue;
            if (tryWriteDynamicNativeObject(
                    lua, value->ludorkDynamicTypeKey(),
                    ludork::detail::CastTypeKey<Element>(), dynamicOwner,
                    dynamicValue)) {
                return dynamicValue;
            }
        }
        return writeOwningLuaObject<Element>(lua, value);
    } else if constexpr (std::is_pointer_v<Value>) {
        if (value == nullptr) {
            return lua_glue::MakeObject(lua, lua_glue::nil);
        }
        const lua_glue::Object owner = nativePointerOwner(lua, value);
        if (!isNil(owner)) {
            return owner;
        }
        return lua_glue::MakeObject(lua, value);
    } else {
        return lua_glue::MakeObject(lua, value);
    }
}

}  // namespace ludork::runtime::binding

namespace lua_glue {

template <typename T, bool AllowNil>
struct Codec<ludork::runtime::binding::LuaArgument<T, AllowNil>> {
    using Argument = ludork::runtime::binding::LuaArgument<T, AllowNil>;
    static constexpr bool native = false;

    static bool Check(lua_State* state, int index) {
        const Object value = lua_glue::Read<Object>(state, index);
        return (AllowNil && ludork::runtime::binding::isNil(value)) ||
               ludork::runtime::binding::canReadLuaValue<T>(value);
    }

    static Argument Read(lua_State* state, int index) {
        if (!Check(state, index)) {
            throw std::invalid_argument(
                "value is not compatible with the requested C++ type");
        }
        return Argument(lua_glue::Read<Object>(state, index));
    }

    static int Push(lua_State* state, const Argument& value) {
        return value.object().push(state);
    }
};

}  // namespace lua_glue
