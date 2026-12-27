#include "ComponentList.hpp"

#include <Runtime/AssetStore.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace ludork::live_debug {
namespace {

constexpr int MaxPage = 64;

int integer(const LuaValue& value) {
    const auto n = value.integer();
    if (n < std::numeric_limits<int>::min() ||
        n > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("List value outside integer range");
    }
    return static_cast<int>(n);
}

double number(const LuaValue& value) {
    const double n = value.number();
    if (!std::isfinite(n) || std::abs(n) > std::numeric_limits<float>::max()) {
        throw std::invalid_argument("Expected a finite float");
    }
    return n;
}

void requireArray(const LuaValue& value, std::size_t length) {
    if (value.type() != LUA_TTABLE || value.size() != length ||
        value.entries(length + 1).size() != length) {
        throw std::invalid_argument("Invalid component field dimensions");
    }
}

template <typename... Values>
LuaValue array(lua_State* state, const Values&... values) {
    LuaValue result = LuaValue::table(state);
    int i = 1;
    (result.set(i++, values), ...);
    return result;
}

LuaValue convertedMember(bool sprites, const std::string& name,
                         const LuaValue& value) {
    const auto state = value.state();
    const LuaValue sf = LuaValue::global(state, "sf");
    if (sprites) {
        if (name == "rotation") {
            return LuaValue::of(state, number(value));
        }
        if (name == "visible") {
            return LuaValue::of(state, value.boolean());
        }
        if (name == "position" || name == "origin" || name == "scale") {
            requireArray(value, 2);
            return sf.get("Vector2f")
                .get("new")
                .call(number(value.get(1)), number(value.get(2)));
        }
        if (name == "textureRect") {
            requireArray(value, 1);
            const auto rect = value.get(1);
            requireArray(rect, 4);
            return sf.get("IntRect").get("new").call(
                integer(rect.get(1)), integer(rect.get(2)),
                integer(rect.get(3)), integer(rect.get(4)));
        }
    } else {
        if (name == "fontSize") {
            const int size = integer(value);
            if (size < 0) {
                throw std::invalid_argument("Invalid billboard font size");
            }
            return value;
        }
        if (name == "kind" || name == "text" || name == "image") {
            const auto text = value.string();
            if (name == "kind" && text != "image" && text != "text") {
                throw std::invalid_argument("Invalid billboard item kind");
            }
            if (name == "image" && !text.empty()) {
                if (!text.starts_with("/Game/Assets/") ||
                    !runtime::assetStore().exists(text) ||
                    LuaValue::module(state, "GlobalCore")
                        .get("TextureManager")
                        .get("load")
                        .call(text)
                        .isNil()) {
                    throw std::invalid_argument("Unknown billboard image");
                }
            }
            return value;
        }
    }
    if (name == "color") {
        requireArray(value, 4);
        for (int index = 1; index <= 4; ++index) {
            const auto channel = value.get(index).integer();
            if (channel < 0 || channel > 255) {
                throw std::invalid_argument("Invalid colour channel");
            }
        }
        return sf.get("Color").get("new").call(value.get(1), value.get(2),
                                               value.get(3), value.get(4));
    }
    throw std::invalid_argument("Unknown list item field: " + name);
}

}  // namespace

bool ComponentList::supports(const LuaValue& component,
                             std::string_view member) {
    if (member != "instances" && member != "items") {
        return false;
    }
    const auto state = component.state();
    const auto type =
        LuaValue::module(state, "Engine")
            .get(member == "instances" ? "InstancedSpriteComponent"
                                       : "BillboardComponent");
    return LuaValue::global(state, "Class")
        .get("isInstance")
        .call(component, type)
        .boolean();
}

ComponentList::ComponentList(const LuaValue& component, std::string_view member)
    : component_(component), sprites_(member == "instances") {}

int ComponentList::count() const {
    return integer(
        component_.method(sprites_ ? "getInstanceCount" : "getItemCount"));
}

int ComponentList::idAt(int index) const {
    return integer(
        component_.method(sprites_ ? "getInstanceIdAt" : "getItemIdAt", index));
}

int ComponentList::indexOf(int id) const {
    return integer(
        component_.method(sprites_ ? "getInstanceIndex" : "getItemIndex", id));
}

LuaValue ComponentList::get(int id) const {
    return component_.method(sprites_ ? "getInstance" : "getItem", id);
}

LuaValue ComponentList::summary() const {
    const auto result = LuaValue::table(component_.state());
    result.set("member", sprites_ ? "instances" : "items");
    result.set("count", count());
    result.set("revision", component_.method(sprites_ ? "getInstanceRevision"
                                                      : "getItemRevision"));
    return result;
}

LuaValue ComponentList::record(const LuaValue& item) const {
    auto state = component_.state();
    auto result = LuaValue::table(state);
    const auto color = item.get("color");
    result.set("color", array(state, color.get("r"), color.get("g"),
                              color.get("b"), color.get("a")));
    if (sprites_) {
        const auto rect = item.get("textureRect");
        const auto position = rect.get("position");
        const auto size = rect.get("size");
        result.set(
            "textureRect",
            array(state, array(state, position.get("x"), position.get("y"),
                               size.get("x"), size.get("y"))));
        for (const auto* name : {"position", "origin", "scale"}) {
            const auto vector = item.get(name);
            result.set(name, array(state, vector.get("x"), vector.get("y")));
        }
        result.set("visible", item.get("visible"));
        result.set("rotation", item.get("rotation"));
    } else {
        for (const auto* name : {"kind", "text", "image", "fontSize"}) {
            result.set(name, item.get(name));
        }
    }
    return result;
}

void ComponentList::edit(int id, const LuaValue& request) const {
    const auto name = request.get("field").string();
    const auto value = convertedMember(sprites_, name, request.get("value"));
    const auto item = get(id);
    item.set(name, value);
    if (!component_.method(sprites_ ? "updateInstance" : "updateItem", id, item)
             .boolean()) {
        throw std::invalid_argument("stale_item");
    }
}

int ComponentList::change(const std::string& op,
                          const LuaValue& request) const {
    const bool add = op == "add";
    const int id = add ? 0 : integer(request.get("rowId"));
    const int index = add ? count() : indexOf(id);
    if (index < 0) {
        throw std::invalid_argument("stale_item");
    }
    if (op == "set") {
        edit(id, request);
        return id;
    }
    if (op == "remove") {
        if (!component_.method(sprites_ ? "removeInstance" : "removeItem", id)
                 .boolean()) {
            throw std::invalid_argument("stale_item");
        }
        const int remaining = count();
        return remaining == 0 ? 0 : idAt(std::min(index, remaining - 1));
    }
    const char* move = sprites_ ? "moveInstance" : "moveItem";
    if (add || op == "duplicate") {
        const auto source =
            add ? LuaValue::module(component_.state(), "Engine")
                      .get(sprites_ ? "SpriteInstance" : "BillboardItem")
                      .get("new")
                      .call(LuaValue::table(component_.state()))
                : get(id);
        const int inserted = integer(
            component_.method(sprites_ ? "addInstance" : "addItem", source));
        if (!add && index + 1 < count() - 1) {
            component_.method(move, inserted, index + 1);
        }
        return inserted;
    }
    if (op == "up" || op == "down") {
        const int target = index + (op == "up" ? -1 : 1);
        if (!component_.method(move, id, target).boolean()) {
            throw std::invalid_argument("List item cannot move further");
        }
        return id;
    }
    throw std::invalid_argument("Unknown component list operation");
}

LuaValue ComponentList::handle(const LuaValue& request) const {
    const auto op = request.get("operation").string();
    const auto null = LuaValue::module(request.state(), "cjson").get("null");
    const auto optionalInteger = [&](const char* name, int fallback) {
        const auto value = request.get(name);
        return value.isNil() || value == null ? fallback : integer(value);
    };
    const int limit = optionalInteger("limit", MaxPage);
    int offset = optionalInteger("offset", 0);
    if (offset < 0 || limit <= 0 || limit > MaxPage) {
        throw std::invalid_argument("Invalid component list page");
    }
    int selected =
        op == "read" ? optionalInteger("rowId", 0) : change(op, request);
    const int total = count();
    const int index = selected > 0 ? indexOf(selected) : -1;
    const auto page = summary();
    if (selected != 0 && index < 0) {
        page.set("selectionLost", true);
        selected = 0;
    }
    if (index >= 0) {
        offset = index / limit * limit;
    } else if (offset >= total) {
        offset = total == 0 ? 0 : (total - 1) / limit * limit;
    }
    auto state = component_.state();
    const auto rows = LuaValue::global(state, "list").call().method("toTable");
    for (int i = 0; i < std::min(limit, total - offset); ++i) {
        const int rowId = idAt(offset + i);
        auto row = LuaValue::table(state);
        row.set("id", rowId);
        row.set("value", record(get(rowId)));
        rows.set(i + 1, row);
    }
    page.set("rows", rows);
    page.set("offset", offset);
    page.set("selectedId", selected);
    return page;
}

}  // namespace ludork::live_debug
