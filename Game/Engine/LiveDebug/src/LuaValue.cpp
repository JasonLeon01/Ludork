#include "LuaValue.hpp"
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>

#include <stdexcept>

namespace ludork::live_debug {
LuaValue LuaValue::take(lua_State* state) {
    LuaValue result;
    result.state_ = state;
    result.ref_ = luaL_ref(state, LUA_REGISTRYINDEX);
    return result;
}

LuaValue LuaValue::fromStack(lua_State* state, int index) {
    lua_pushvalue(state, index);
    return take(state);
}

LuaValue LuaValue::fromThread(lua_State* state, int index, lua_State* main) {
    auto value = fromStack(state, index);
    value.state_ = main;
    return value;
}

LuaValue::LuaValue(const LuaValue& other) : state_(other.state_) {
    if (!other.isNil()) {
        other.push();
        ref_ = luaL_ref(state_, LUA_REGISTRYINDEX);
    }
}

LuaValue::LuaValue(LuaValue&& other) noexcept
    : state_(other.state_), ref_(std::exchange(other.ref_, LUA_REFNIL)) {}

LuaValue& LuaValue::operator=(LuaValue other) noexcept {
    std::swap(state_, other.state_);
    std::swap(ref_, other.ref_);
    return *this;
}

LuaValue::~LuaValue() {
    if (!isNil()) {
        luaL_unref(state_, LUA_REGISTRYINDEX, ref_);
    }
}

void LuaValue::push(lua_State* target) const {
    if (isNil()) {
        lua_pushnil(target);
    } else {
        lua_rawgeti(target, LUA_REGISTRYINDEX, ref_);
    }
}

LuaValue LuaValue::table(lua_State* state) {
    lua_newtable(state);
    return take(state);
}

LuaValue LuaValue::weakTable(lua_State* state, const char* mode) {
    lua_newtable(state);
    lua_newtable(state);
    lua_pushstring(state, mode);
    lua_setfield(state, -2, "__mode");
    lua_setmetatable(state, -2);
    return take(state);
}

LuaValue LuaValue::global(lua_State* state, std::string_view name) {
    lua_pushglobaltable(state);
    return take(state).get(name);
}

LuaValue LuaValue::module(lua_State* state, std::string_view name) {
    return global(state, "require").call(name);
}

void LuaValue::checkCall(lua_State* state, int args, int results) {
    int status = standard::protectedLuaCall(state, args, results);
    if (status != LUA_OK) {
        const std::string message = standard::luaErrorMessage(state, -1);
        lua_pop(state, 1);
        throw std::runtime_error(message);
    }
}

int LuaValue::type() const {
    if (isNil()) {
        return LUA_TNIL;
    }
    lua_glue::StackGuard stack(state_);
    push();
    return lua_type(state_, -1);
}

bool LuaValue::isInteger() const {
    if (isNil()) {
        return false;
    }
    lua_glue::StackGuard stack(state_);
    push();
    return lua_isinteger(state_, -1);
}

bool LuaValue::truthy() const {
    if (isNil()) {
        return false;
    }
    lua_glue::StackGuard stack(state_);
    push();
    return lua_toboolean(state_, -1);
}

bool LuaValue::boolean() const {
    if (type() != LUA_TBOOLEAN) {
        throw std::invalid_argument("Expected a boolean");
    }
    return truthy();
}

bool LuaValue::operator==(const LuaValue& other) const {
    if (isNil() || other.isNil()) {
        return isNil() && other.isNil();
    }
    lua_glue::StackGuard stack(state_);
    push();
    other.push(state_);
    return standard::compareLuaValues(state_, -2, -1, LUA_OPEQ);
}

lua_Integer LuaValue::integer() const {
    if (type() != LUA_TNUMBER) {
        throw std::invalid_argument("Expected an integer");
    }
    lua_glue::StackGuard stack(state_);
    push();
    int valid{};
    auto result = lua_tointegerx(state_, -1, &valid);
    if (!valid) {
        throw std::invalid_argument("Expected an integer");
    }
    return result;
}

lua_Number LuaValue::number() const {
    if (type() != LUA_TNUMBER) {
        throw std::invalid_argument("Expected a number");
    }
    lua_glue::StackGuard stack(state_);
    push();
    return lua_tonumber(state_, -1);
}

std::string LuaValue::string() const {
    if (type() != LUA_TSTRING) {
        throw std::invalid_argument("Expected a string");
    }
    lua_glue::StackGuard stack(state_);
    push();
    std::size_t length{};
    const char* value = lua_tolstring(state_, -1, &length);
    return std::string(value, length);
}

std::string LuaValue::toString() const {
    if (isNil()) {
        return "nil";
    }
    return global(state_, "tostring").call(*this).string();
}

std::size_t LuaValue::size() const {
    const auto length = invoke(
        [](lua_State* state) {
            lua_len(state, 1);
            return 1;
        },
        *this);
    return static_cast<std::size_t>(length.integer());
}

std::vector<std::pair<LuaValue, LuaValue>> LuaValue::entries(
    std::size_t limit) const {
    if (!state_) {
        throw std::logic_error("Missing Lua state");
    }
    std::vector<std::pair<LuaValue, LuaValue>> result;
    lua_glue::StackGuard stack(state_);
    global(state_, "pairs").push();
    push();
    checkCall(state_, 1, 3);
    const int iterator = lua_absindex(state_, -3);
    while (result.size() < limit) {
        lua_pushvalue(state_, iterator);
        lua_pushvalue(state_, iterator + 1);
        lua_pushvalue(state_, iterator + 2);
        checkCall(state_, 2, 2);
        if (lua_isnil(state_, -2)) {
            break;
        }
        result.emplace_back(fromStack(state_, -2), fromStack(state_, -1));
        lua_pop(state_, 1);
        lua_replace(state_, -2);
    }
    return result;
}

std::vector<LuaValue> LuaValue::items() const {
    std::vector<LuaValue> result;
    for (;;) {
        LuaValue item = get(result.size() + 1);
        if (item.isNil()) {
            return result;
        }
        result.push_back(std::move(item));
    }
}
}  // namespace ludork::live_debug
