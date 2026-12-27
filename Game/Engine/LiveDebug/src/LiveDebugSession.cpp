#include "LiveDebugSession.hpp"

#include "Values.hpp"

#include <cstdio>
#include <map>
#include <stdexcept>
#include <utility>

namespace ludork::live_debug {
namespace {
constexpr std::size_t MaximumTileRequestCells = 128;

bool isInstance(const LuaValue& value, const char* module) {
    auto state = value.state();
    const auto type =
        LuaValue::global(state, "package").get("loaded").get(module);
    return !type.isNil() && LuaValue::global(state, "Class")
                                .get("isInstance")
                                .call(value, type)
                                .truthy();
}

LuaValue currentScene(lua_State* state) {
    return LuaValue::module(state, "GlobalCore")
        .get("SceneManager")
        .get("getScene")
        .call();
}

std::string resolveView(lua_State* state, View& view, std::string& key) {
    auto scene = currentScene(state);
    if (scene.isNil() || !isInstance(scene, "Source.Scenes.MapSceneBase") ||
        !scene.method("isGameplayRequestActive").truthy()) {
        return "no_scene";
    }
    auto instance = scene.method("getGameInstance");
    auto player = instance.method("getPlayer");
    if (player.isNil() || player.method("isDestroyed").truthy()) {
        return "no_player";
    }
    view.player = player;
    view.gameMap = player.method("getMap");
    if (view.gameMap.isNil()) {
        return "no_map";
    }
    if (view.gameMap.method("isWorldMap").truthy()) {
        view.region = view.gameMap.method("getRegionPosition",
                                          player.method("getMapCell"));
        if (view.region.isNil()) {
            return "world_hole";
        }
        key = view.region.get("path").string();
        auto payload = view.region.get("payload");
        auto builder = view.region.get("backgroundBuilder");
        if (payload.isNil() || !view.region.get("publishState").isNil() ||
            (!builder.isNil() && !builder.get("completed").truthy())) {
            return "loading_map";
        }
        view.tilemap = payload.get("terrain").method("getTilemap");
        view.x = static_cast<int>(view.region.get("x").integer());
        view.y = static_cast<int>(view.region.get("y").integer());
        view.width = static_cast<int>(view.region.get("width").integer());
        view.height = static_cast<int>(view.region.get("height").integer());
    } else {
        auto path = instance.method("getCurrentMapPath");
        if (!path.isNil()) {
            key = path.string();
        }
        view.tilemap = view.gameMap.method("getTilemap");
        auto size = view.gameMap.method("getSize");
        view.width = static_cast<int>(size.get("x").integer());
        view.height = static_cast<int>(size.get("y").integer());
    }
    return "ready";
}

std::pair<lua_Integer, lua_Integer> position(const View& view,
                                             const LuaValue& request) {
    const auto x = request.get("x").integer();
    const auto y = request.get("y").integer();
    if (x < 0 || y < 0 || x >= view.width || y >= view.height) {
        throw std::invalid_argument("Position is outside the current map");
    }
    return {x + view.x, y + view.y};
}

void paint(const View& view, const LuaValue& request) {
    const auto name = request.get("layer").string();
    auto layer = view.tilemap.method("getLayer", name);
    if (layer.isNil()) {
        throw std::invalid_argument("Layer is not present on the current map");
    }
    if (!layer.method("getVisible").truthy()) {
        throw std::invalid_argument("The selected tile layer is hidden");
    }
    auto count = layer.method("getTilesetTileCount").integer();
    auto tiles = request.get("tiles");
    if (tiles.type() != LUA_TTABLE) {
        throw std::invalid_argument("Tiles must be an array");
    }
    if (tiles.size() > MaximumTileRequestCells) {
        throw std::invalid_argument("A tile request cannot contain more than " +
                                    std::to_string(MaximumTileRequestCells) +
                                    " cells");
    }
    lua_State* state = request.state();
    auto null = LuaValue::module(state, "cjson").get("null");
    std::map<std::pair<lua_Integer, lua_Integer>, LuaValue> cells;
    for (const auto& tile : tiles.items()) {
        if (tile.type() != LUA_TTABLE) {
            throw std::invalid_argument("Each tile must be an object");
        }
        auto cell = position(view, tile);
        auto id = tile.get("tileId");
        if (id.isNil() || id == null ||
            (id.type() == LUA_TSTRING && id.string().empty())) {
            id = {};
        } else if (id.type() == LUA_TSTRING) {
            if (!LuaValue::module(state, "Global.Data")
                     .get("HasAutoTile")
                     .call(id)
                     .truthy()) {
                throw std::invalid_argument("Unknown autotile: " + id.string());
            }
        } else if (id.type() == LUA_TNUMBER) {
            auto index = id.integer();
            if (index < 0 || index >= count) {
                throw std::invalid_argument(
                    "Tile ID is outside the layer tileset");
            }
            id = LuaValue::of(state, index);
        } else {
            throw std::invalid_argument("Invalid tile ID");
        }
        cells[cell] = std::move(id);
    }
    auto vector = LuaValue::global(state, "sf").get("Vector2i").get("new");
    struct Group {
        LuaValue id;
        LuaValue positions;
        int size{};
    };
    std::map<std::pair<int, std::string>, Group> groups;
    for (const auto& [cell, id] : cells) {
        auto point = vector.call(cell.first, cell.second);
        if (view.gameMap.method("getTerrainTile", name, point) == id) {
            continue;
        }
        auto& group = groups[{id.type(), id.toString()}];
        if (group.size == 0) {
            group.id = id;
            group.positions = LuaValue::table(state);
        }
        group.positions.set(++group.size, point);
    }
    for (const auto& entry : groups) {
        const auto& group = entry.second;
        view.gameMap.method("setTerrainTiles", name, group.positions, group.id);
    }
}

void stopMovement(const View& view, const LuaValue& actor) {
    if (actor == view.player) {
        auto scene = currentScene(actor.state());
        auto cancel = scene.get("cancelAutoPath");
        if (cancel.type() == LUA_TFUNCTION) {
            cancel.call(scene);
        }
    }
    if (isInstance(actor, "Global.BaseActor")) {
        actor.method("stop");
    }
}

void addInfo(const LuaValue& result, const LuaValue& actor,
             const std::string& id) {
    result.set("info", readValues(actor, id));
}
}  // namespace

LiveDebugSession::LiveDebugSession(lua_State* state)
    : state_(state),
      snapshot_(state),
      debugger_(state, snapshot_),
      tiles_(state),
      mapRef_(LuaValue::weakTable(state, "v")) {}

LiveDebugSession::~LiveDebugSession() {
    try {
        tiles_.reset();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[EditorBridge] %s\n", error.what());
    }
}

View LiveDebugSession::currentView() {
    View view;
    std::string key;
    const auto status = resolveView(state_, view, key);
    LuaValue owner;
    if (status == "ready") {
        owner = view.region.isNil() ? view.gameMap
                                    : view.region.get("payload").get("terrain");
    }
    if (view.gameMap != mapRef_.get(1) || key != mapKey_ || status != status_ ||
        (enabled_ && owner != tiles_.owner())) {
        context_ = std::to_string(++generation_);
        mapRef_.set(1, view.gameMap);
        mapKey_ = key;
        status_ = status;
        tiles_.reset();
    }
    if (enabled_ && !owner.isNil()) {
        tiles_.bind(owner);
    }
    return view;
}

LuaValue LiveDebugSession::response(std::string_view error) const {
    auto result = LuaValue::table(state_);
    result.set("success", error.empty());
    if (!error.empty()) {
        result.set("error", error);
    }
    result.set("context", context_);
    result.set("status", status_);
    result.set("editable", status_ == "ready");
    result.set("mapKey", mapKey_.ends_with(".json")
                             ? mapKey_.substr(0, mapKey_.size() - 5)
                             : mapKey_);
    return result;
}

LuaValue LiveDebugSession::poll(const LuaValue& request, const View& view,
                                std::string_view action) {
    auto result = response();
    if (status_ != "ready") {
        return result;
    }
    const bool refresh =
        action == "start" ||
        request.get("context") != LuaValue::of(state_, context_);
    const auto known = request.get("spriteRevisions");
    auto actors = snapshot_.actors(view, refresh ? LuaValue{} : known);
    result.set("actors", actors);
    auto [full, changes] = tiles_.collect(view, refresh);
    if (full) {
        result.set("map", snapshot_.map(view, known.type() == LUA_TTABLE
                                                  ? LuaValue::table(state_)
                                                  : actors));
    }
    result.set("tileUpdated", full || !changes.isNil());
    result.set("tileChanges", changes);
    const auto actorId = request.get("actorId");
    if (actorId.type() == LUA_TSTRING &&
        (action == "setVariable" ||
         request.get("includeInfo") == LuaValue::of(state_, true))) {
        const auto id = actorId.string();
        auto actor = snapshot_.findActor(id, view);
        if (!actor.isNil()) {
            addInfo(result, actor, id);
        }
    }
    return result;
}

bool LiveDebugSession::waitingForStartup() const noexcept {
    return debugger_.waitingForStartup();
}

void LiveDebugSession::disconnect() noexcept {
    debugger_.disconnect();
}

LuaValue LiveDebugSession::handle(const LuaValue& request) {
    auto action = request.get("action").string();
    if (action.starts_with("blueprint")) {
        return debugger_.handle(request, action);
    }
    if (debugger_.blocksMap()) {
        auto result = LuaValue::table(state_);
        result.set("success", true);
        result.set("blocked", true);
        return result;
    }
    if (action == "start") {
        enabled_ = true;
    }
    auto view = currentView();
    if (!enabled_) {
        return response("not_started");
    }
    if (action == "start" || action == "poll") {
        return poll(request, view, action);
    }
    if (request.get("context") != LuaValue::of(state_, context_)) {
        return response("stale_context");
    }
    if (status_ != "ready") {
        return response(status_);
    }
    if (action == "tiles") {
        paint(view, request);
        return poll(request, currentView(), action);
    }
    auto id = request.get("actorId").string();
    auto actor = snapshot_.findActor(id, view);
    if (actor.isNil()) {
        return response("actor_missing");
    }
    if (action == "info") {
        auto result = response();
        addInfo(result, actor, id);
        return result;
    }
    if (action == "componentList") {
        auto result = response();
        result.set("actorId", id);
        result.set("component", request.get("component"));
        result.set("page", componentListPage(actor, request));
        return result;
    }
    if (action == "move") {
        if (!actor.method("getParent").isNil()) {
            return response("child_actor_move_forbidden");
        }
        auto [x, y] = position(view, request);
        stopMovement(view, actor);
        actor.method("setMapPosition", LuaValue::global(state_, "sf")
                                           .get("Vector2f")
                                           .get("new")
                                           .call(x, y));
        view.gameMap.method("markPassabilityDirty");
    } else if (action == "delete") {
        stopMovement(view, actor);
        actor.method("destroy");
    } else if (action == "setVariable") {
        writeValue(actor, request.get("name"), request.get("value"));
    } else {
        return response("unknown_action");
    }
    return poll(request, currentView(), action);
}
}  // namespace ludork::live_debug
