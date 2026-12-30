#include "Snapshot.hpp"

#include "View.hpp"

#include <stdexcept>
#include <string_view>

namespace ludork::live_debug {
namespace {

template <typename... Values>
LuaValue array(lua_State* state, const Values&... values) {
    const LuaValue result = LuaValue::table(state);
    int index = 0;
    (result.set(++index, values), ...);
    return result;
}

LuaValue vector(const LuaValue& value) {
    return array(value.state(), value.get("x"), value.get("y"));
}

LuaValue colour(const LuaValue& value) {
    return array(value.state(), value.get("r"), value.get("g"), value.get("b"),
                 value.get("a"));
}

bool belongsToMap(const View& view, const LuaValue& actor) {
    return !actor.isNil() && !actor.method("isDestroyed").truthy() &&
           actor.method("getMap") == view.gameMap;
}

bool inRegion(const View& view, const LuaValue& position) {
    if (view.region.isNil()) {
        return true;
    }
    const auto x = position.get("x").integer() - view.x;
    const auto y = position.get("y").integer() - view.y;
    return x >= 0 && y >= 0 && x < view.width && y < view.height;
}

std::string classPath(const LuaValue& actor, const LuaValue& classes,
                      const LuaValue& engine) {
    const LuaValue actorType = classes.get("type").call(actor);
    const LuaValue blueprint = actorType.rawGet("__blueprintClassPath");
    if (blueprint.type() == LUA_TSTRING) {
        return blueprint.string();
    }
    const LuaValue moduleName =
        engine.get("getClassModulePath").call(actorType);
    if (moduleName.type() != LUA_TSTRING) {
        return "Engine.Actor";
    }
    const std::string path = moduleName.string();
    if (path == "Engine") {
        for (const auto& [name, value] : engine.entries()) {
            if (value == actorType) {
                return "Engine." + name.string();
            }
        }
    }
    const std::string stem = path.substr(path.find_last_of('.') + 1);
    return path + "." + (stem.empty() ? "Actor" : stem);
}

LuaValue fog(const LuaValue& settings) {
    const LuaValue result = LuaValue::table(settings.state());
    for (const char* field :
         {"enabled", "density", "scale", "turbulence", "seed"}) {
        result.set(field, settings.get(field));
    }
    result.set("colour", colour(settings.get("colour")));
    result.set("velocity", vector(settings.get("velocity")));
    return result;
}

LuaValue light(const LuaValue& actor, const LuaValue& component,
               const View& view, lua_Integer cellSize, const LuaValue& null) {
    if (component.isNil() || component.get("lightRadius").number() <= 0) {
        return null;
    }
    const LuaValue bounds = actor.method("getLocalBounds");
    const LuaValue origin = bounds.get("position");
    const LuaValue size = bounds.get("size");
    const LuaValue offset = component.get("lightOffset");
    const auto centre = [&](std::string_view axis) {
        return static_cast<float>(origin.get(axis).number()) +
               static_cast<float>(size.get(axis).number()) * 0.5f +
               static_cast<float>(offset.get(axis).number());
    };
    lua_State* state = actor.state();
    const LuaValue point = LuaValue::global(state, "sf")
                               .get("Vector2f")
                               .get("new")
                               .call(centre("x"), centre("y"));
    const LuaValue position =
        actor.method("getTransform").method("transformPoint", point);
    const LuaValue result = LuaValue::table(state);
    result.set("position",
               array(state, position.get("x").number() - view.x * cellSize,
                     position.get("y").number() - view.y * cellSize));
    result.set("colour", colour(component.get("lightColour")));
    result.set("radius", component.get("lightRadius"));
    result.set("intensity", 1);
    return result;
}

void appendXY(lua_State* state, int index) {
    lua_getfield(state, -1, "x");
    lua_rawseti(state, -3, index);
    lua_getfield(state, -1, "y");
    lua_rawseti(state, -3, index + 1);
    lua_pop(state, 1);
}

void pushInstanceRecords(lua_State* state, int component) {
    lua_getfield(state, component, "instances");
    const int source = lua_gettop(state);
    const int count = static_cast<int>(lua_rawlen(state, source));
    lua_createtable(state, count, 0);
    const int instances = lua_gettop(state);
    for (int index = 1; index <= count; ++index) {
        lua_geti(state, source, index);
        const int instance = lua_gettop(state);
        lua_createtable(state, 0, 7);
        const int item = lua_gettop(state);
        lua_getfield(state, instance, "textureRect");
        const int rect = lua_gettop(state);
        lua_createtable(state, 4, 0);
        lua_getfield(state, rect, "position");
        appendXY(state, 1);
        lua_getfield(state, rect, "size");
        appendXY(state, 3);
        lua_setfield(state, item, "textureRect");
        lua_pop(state, 1);
        for (const char* name : {"position", "scale", "origin"}) {
            lua_createtable(state, 2, 0);
            lua_getfield(state, instance, name);
            appendXY(state, 1);
            lua_setfield(state, item, name);
        }
        lua_getfield(state, instance, "color");
        const int color = lua_gettop(state);
        lua_createtable(state, 4, 0);
        int channel = 1;
        for (const char* name : {"r", "g", "b", "a"}) {
            lua_getfield(state, color, name);
            lua_rawseti(state, -2, channel++);
        }
        lua_setfield(state, item, "color");
        lua_pop(state, 1);
        for (const char* name : {"rotation", "visible"}) {
            lua_getfield(state, instance, name);
            lua_setfield(state, item, name);
        }
        lua_rawseti(state, instances, index);
        lua_pop(state, 1);
    }
    lua_remove(state, source);
}

lua_Integer instanceInteger(lua_State* state, int component,
                            const char* method) {
    lua_getfield(state, component, method);
    lua_pushvalue(state, component);
    lua_call(state, 1, 1);
    const lua_Integer value = luaL_checkinteger(state, -1);
    lua_pop(state, 1);
    return value;
}

int copySpriteInstances(lua_State* state) {
    constexpr int actor = 1;
    constexpr int cache = 2;
    constexpr int component = 3;
    lua_pushvalue(state, actor);
    lua_rawget(state, cache);
    const int previous = lua_gettop(state);
    if (lua_isnil(state, component) ||
        instanceInteger(state, component, "getInstanceCount") == 0 ||
        lua_getfield(state, component, "texture") != LUA_TSTRING ||
        lua_rawlen(state, -1) == 0) {
        if (!lua_isnil(state, previous)) {
            lua_pushvalue(state, actor);
            lua_pushnil(state);
            lua_rawset(state, cache);
        }
        return 0;
    }
    const int texture = lua_gettop(state);
    lua_createtable(state, 0, 4);
    const int result = lua_gettop(state);
    lua_pushvalue(state, texture);
    lua_setfield(state, result, "texture");
    for (const char* name : {"material", "materialParameters"}) {
        lua_getfield(state, component, name);
        lua_setfield(state, result, name);
    }

    const auto revision =
        instanceInteger(state, component, "getInstanceRevision");
    lua_pushinteger(state, revision);
    lua_setfield(state, result, "revision");
    if (lua_istable(state, previous)) {
        lua_getfield(state, previous, "component");
        lua_getfield(state, previous, "revision");
        const bool current = lua_tointeger(state, -1) == revision &&
                             lua_compare(state, -2, component, LUA_OPEQ);
        lua_pop(state, 2);
        if (current) {
            lua_getfield(state, previous, "instances");
            lua_setfield(state, result, "instances");
            return 1;
        }
    }
    pushInstanceRecords(state, component);
    const int instances = lua_gettop(state);
    lua_pushvalue(state, actor);
    lua_createtable(state, 0, 3);
    lua_pushvalue(state, component);
    lua_setfield(state, -2, "component");
    lua_pushinteger(state, revision);
    lua_setfield(state, -2, "revision");
    lua_pushvalue(state, instances);
    lua_setfield(state, -2, "instances");
    lua_rawset(state, cache);
    lua_setfield(state, result, "instances");
    return 1;
}

LuaValue visual(const LuaValue& actor, const View& view, const LuaValue& cell,
                const LuaValue& classes, const LuaValue& engine,
                const LuaValue& textureManager, const LuaValue& null,
                lua_Integer cellSize, const LuaValue& snapshots) {
    lua_State* state = actor.state();
    const LuaValue result = LuaValue::table(state);
    const LuaValue texture = actor.method("getTexture");
    const LuaValue path = texture.isNil()
                              ? LuaValue{}
                              : textureManager.get("getPath").call(texture);
    result.set("texturePath", path.isNil() ? "" : path.string());
    const LuaValue rectangle = actor.method("getTextureRect");
    const LuaValue start = rectangle.get("position");
    const LuaValue size = rectangle.get("size");
    result.set("textureRect", array(state, start.get("x"), start.get("y"),
                                    size.get("x"), size.get("y")));
    result.set("isCharacter",
               classes.get("isInstance").call(actor, engine.get("Character")));
    const LuaValue position = actor.method("getPosition");
    const LuaValue translation = actor.method("getTranslation");
    const auto translate = [&](std::string_view axis) {
        return position.get(axis).number() -
               cell.get(axis).integer() * cellSize +
               translation.get(axis).number();
    };
    result.set("translation", array(state, translate("x"), translate("y")));
    result.set("scale", vector(actor.method("getScale")));
    result.set("origin", vector(actor.method("getOrigin")));
    result.set("rotation", actor.method("getRotation").method("asDegrees"));
    const LuaValue visible = actor.method("isVisibleInHierarchy");
    result.set("visible", visible);
    result.set("surfaceProperties",
               actor.get("surfaceProperties").method("asDict"));
    result.set("material", actor.method("getMaterial"));
    result.set("materialParameters", actor.get("materialParameters"));
    LuaValue lamp;
    LuaValue instances;
    const auto components = actor.get("components").items();
    if (!components.empty()) {
        const auto isInstance = classes.get("isInstance");
        const auto lightType = engine.get("LightComponent");
        const auto spriteType = engine.get("InstancedSpriteComponent");
        for (const auto& component : components) {
            if (visible.truthy() &&
                isInstance.call(component, lightType).truthy()) {
                lamp = component;
            } else if (isInstance.call(component, spriteType).truthy()) {
                instances = component;
            }
        }
    }
    result.set("light", light(actor, lamp, view, cellSize, null));
    const auto group = LuaValue::of(state, &copySpriteInstances)
                           .call(actor, snapshots, instances);
    if (!group.isNil()) {
        result.set("instancedSpriteComp", group);
    }
    return result;
}

int copyTileRow(lua_State* state) {
    const int width = static_cast<int>(luaL_checkinteger(state, 2));
    const bool autoTiles = !lua_isnoneornil(state, 4);
    lua_createtable(state, width, 0);
    for (int x = 1; x <= width; ++x) {
        if (lua_isnil(state, 1)) {
            lua_pushnil(state);
        } else {
            lua_geti(state, 1, x);
        }
        if (autoTiles && lua_type(state, -1) == LUA_TNUMBER) {
            lua_getfield(state, 4, "getAutoTileKey");
            lua_pushvalue(state, 4);
            lua_pushvalue(state, -3);
            lua_call(state, 2, 1);
            lua_remove(state, -2);
        } else if (autoTiles && (lua_type(state, -1) != LUA_TSTRING ||
                                 lua_rawlen(state, -1) == 0)) {
            lua_pop(state, 1);
            lua_pushnil(state);
        }
        if (lua_isnil(state, -1)) {
            lua_pop(state, 1);
            lua_pushvalue(state, 3);
        }
        lua_rawseti(state, -2, x);
    }
    return 1;
}

LuaValue layerSnapshot(const View& view, const LuaValue& name,
                       const LuaValue& null) {
    const LuaValue layer = view.tilemap.method("getLayer", name);
    if (layer.isNil()) {
        throw std::runtime_error("Missing tile layer " + name.string());
    }
    lua_State* state = layer.state();
    const LuaValue data = layer.method("getData");
    const LuaValue tiles = data.get("tiles");
    const LuaValue autoTiles = data.get("autoTiles");
    const LuaValue tileRows = LuaValue::table(state);
    const LuaValue autoRows = LuaValue::table(state);
    const LuaValue copyRow = LuaValue::of(state, &copyTileRow);
    for (int y = 1; y <= view.height; ++y) {
        tileRows.set(y, copyRow.call(tiles.get(y), view.width, null));
        autoRows.set(y,
                     copyRow.call(autoTiles.get(y), view.width, null, layer));
    }
    const LuaValue result = LuaValue::table(state);
    result.set("layerName", name);
    result.set("layerTileset", data.get("layerTilesetKey"));
    result.set("visible", layer.method("getVisible"));
    result.set("tiles", tileRows);
    result.set("autoTiles", autoRows);
    return result;
}

}  // namespace

Snapshot::Snapshot(lua_State* state)
    : actorIds_(LuaValue::weakTable(state, "k")),
      actorsById_(LuaValue::weakTable(state, "v")),
      instanceSnapshots_(LuaValue::weakTable(state, "k")) {}

LuaValue Snapshot::actorId(const LuaValue& actor) {
    LuaValue id = actorIds_.get(actor);
    if (id.isNil()) {
        id = LuaValue::of(actor.state(), std::to_string(++nextActorId_));
        actorIds_.set(actor, id);
        actorsById_.set(id, actor);
    }
    return id;
}

LuaValue Snapshot::findActor(const std::string& id, const View& view) const {
    const LuaValue actor = lookup(id);
    if (!belongsToMap(view, actor) ||
        (!view.region.isNil() && !inRegion(view, actor.method("getMapCell")))) {
        return {};
    }
    return actor;
}

LuaValue Snapshot::lookup(const std::string& id) const {
    return actorsById_.get(id);
}

LuaValue Snapshot::actors(const View& view, const LuaValue& spriteRevisions) {
    lua_State* state = view.gameMap.state();
    const LuaValue classes = LuaValue::global(state, "Class");
    const LuaValue engine = LuaValue::module(state, "Engine");
    const LuaValue textureManager =
        LuaValue::module(state, "GlobalCore").get("TextureManager");
    const LuaValue null = LuaValue::module(state, "cjson").get("null");
    const auto cellSize = engine.get("GetCellSize").call().integer();
    const LuaValue result = LuaValue::table(state);
    const LuaValue order = view.tilemap.method("getLayerNameList");
    const LuaValue list = LuaValue::global(state, "list");
    for (const LuaValue& layer : order.items()) {
        result.set(layer, list.call().method("toTable"));
    }
    const LuaValue seen = LuaValue::table(state);
    const auto append = [&](const auto& self, const LuaValue& actor,
                            const LuaValue& inheritedLayer) -> void {
        if (actor.isNil() || seen.get(actor).truthy() ||
            !belongsToMap(view, actor)) {
            return;
        }
        seen.set(actor, true);
        const LuaValue position = actor.method("getMapCell");
        LuaValue layer = view.gameMap.method("getActorLayer", actor);
        if (layer.isNil()) {
            layer = inheritedLayer.isNil() ? order.get(1) : inheritedLayer;
        }
        if (!layer.isNil() && inRegion(view, position)) {
            LuaValue rows = result.get(layer);
            if (rows.isNil()) {
                rows = list.call().method("toTable");
                result.set(layer, rows);
            }
            const std::string path = classPath(actor, classes, engine);
            const LuaValue row = LuaValue::table(state);
            row.set("bp", path);
            row.set("type", path);
            const LuaValue tag = actor.method("getMapTag");
            row.set("tag", tag.isNil() ? "" : tag.string());
            const LuaValue id = actorId(actor);
            row.set("runtimeId", id);
            const LuaValue parent = actor.method("getParent");
            if (!parent.isNil()) {
                row.set("parentRuntimeId", actorId(parent));
            }
            row.set("position",
                    array(state, position.get("x").integer() - view.x,
                          position.get("y").integer() - view.y));
            const auto appearance =
                visual(actor, view, position, classes, engine, textureManager,
                       null, cellSize, instanceSnapshots_);
            if (spriteRevisions.type() == LUA_TTABLE) {
                const auto group = appearance.get("instancedSpriteComp");
                if (!group.isNil() &&
                    spriteRevisions.get(id) == group.get("revision")) {
                    group.set("instances", nullptr);
                }
            }
            row.set("visual", appearance);
            rows.set(rows.size() + 1, row);
        }
        for (const LuaValue& child : actor.method("getChildren").items()) {
            self(self, child, layer);
        }
    };
    for (const LuaValue& actor : view.gameMap.method("getAllActors").items()) {
        append(append, actor, {});
    }
    append(append, view.player, {});
    return result;
}

LuaValue Snapshot::map(const View& view, const LuaValue& actors) const {
    lua_State* state = view.gameMap.state();
    const LuaValue order = view.tilemap.method("getLayerNameList");
    const LuaValue null = LuaValue::module(state, "cjson").get("null");
    const LuaValue layers = LuaValue::table(state);
    for (const LuaValue& name : order.items()) {
        layers.set(name, layerSnapshot(view, name, null));
    }
    const LuaValue result = LuaValue::table(state);
    result.set("mapName", view.gameMap.get("mapName"));
    result.set("width", view.width);
    result.set("height", view.height);
    result.set("layerOrder", order);
    result.set("layers", layers);
    result.set("actors", actors);
    result.set("BPClassVarChanged", LuaValue::table(state));
    result.set("ambientLight", colour(view.gameMap.method("getAmbientLight")));
    result.set("panorama", LuaValue::module(state, "GlobalCore")
                               .get("PanoramaController")
                               .get("getPath")
                               .call());
    result.set("fog", fog(view.gameMap.method("getFogSettings")));
    if (!view.region.isNil()) {
        result.set("renderOrigin", array(state, view.x, view.y));
        result.set("renderWorldSize", vector(view.gameMap.method("getSize")));
        const LuaValue regionSettings = view.gameMap.method(
            "getRegionFogSettings", view.region.get("path"));
        if (!regionSettings.isNil()) {
            result.set("regionFog", fog(regionSettings));
        }
    }
    return result;
}

}  // namespace ludork::live_debug
