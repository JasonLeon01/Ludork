#include "Tiles.hpp"

#include "View.hpp"

#include <LuaError.hpp>

#include <stdexcept>

namespace ludork::live_debug {
namespace {

constexpr std::size_t MaxPendingCells = 4096;

}  // namespace

Tiles::Tiles(lua_State* state)
    : ownerRef_(LuaValue::weakTable(state, "v")),
      layers_(LuaValue::table(state)),
      published_(LuaValue::table(state)),
      pending_(LuaValue::table(state)) {}

Tiles::~Tiles() {
    detach();
}

LuaValue Tiles::owner() const {
    return ownerRef_.get(1);
}

void Tiles::detach() {
    if (listener_ != nullptr) {
        *listener_ = nullptr;
        listener_ = nullptr;
        subscription_ = {};
    }
}

void Tiles::reset() {
    detach();
    const LuaValue previous = owner();
    lua_State* state = ownerRef_.state();
    if (!previous.isNil()) {
        LuaValue::module(state, "Global.GameMap.TerrainChanges")
            .get("Unsubscribe")
            .call(previous);
        ownerRef_.set(1, nullptr);
    }
    layers_ = LuaValue::table(state);
    published_ = LuaValue::table(state);
    pending_ = LuaValue::table(state);
    pendingCount_ = 0;
    layout_.clear();
    width_ = 0;
    height_ = 0;
    needsFullMap_ = true;
}

void Tiles::bind(const LuaValue& owner) {
    if (listener_ != nullptr && owner == this->owner()) {
        return;
    }
    reset();
    lua_State* state = ownerRef_.state();
    const LuaValue terrain =
        LuaValue::module(state, "Global.GameMap.TerrainChanges");
    listener_ =
        static_cast<Tiles**>(lua_newuserdatauv(state, sizeof(Tiles*), 0));
    *listener_ = this;
    subscription_ = LuaValue::fromStack(state, -1);
    lua_pushcclosure(state, notify, 1);
    const LuaValue callback = LuaValue::fromStack(state, -1);
    lua_pop(state, 1);
    terrain.get("Subscribe").call(owner, callback);
    ownerRef_.set(1, owner);
}

int Tiles::notify(lua_State* state) {
    auto** listener =
        static_cast<Tiles**>(lua_touserdata(state, lua_upvalueindex(1)));
    if (listener == nullptr || *listener == nullptr) {
        return 0;
    }
    return standard::protectedLuaCallback(state, [=] {
        (*listener)->onTerrainChanged(state);
        return 0;
    });
}

void Tiles::onTerrainChanged(lua_State* state) {
    const LuaValue name = LuaValue::fromStack(state, 1);
    const LuaValue previous = LuaValue::fromStack(state, 4);
    const LuaValue publishedLayers = LuaValue::of(state, published_);
    const LuaValue published = publishedLayers.get(name);
    if (previous != (published.isNil() ? LuaValue::of(state, layers_).get(name)
                                       : published)) {
        needsFullMap_ = true;
    }
    publishedLayers.set(name, LuaValue::fromStack(state, 5));
    if (needsFullMap_) {
        return;
    }
    const LuaValue id = LuaValue::fromStack(state, 3);
    const LuaValue null = LuaValue::module(state, "cjson").get("null");
    const LuaValue tile = id.type() == LUA_TNUMBER ? id : null;
    const LuaValue autoTile =
        id.type() == LUA_TSTRING && !id.string().empty() ? id : null;
    const LuaValue pending = LuaValue::of(state, pending_);
    LuaValue cells = pending.get(name);
    if (cells.isNil()) {
        cells = LuaValue::table(state);
        pending.set(name, cells);
    }
    const LuaValue positions = LuaValue::fromStack(state, 2);
    for (std::size_t index = 1;; ++index) {
        const LuaValue position = positions.get(index);
        if (position.isNil()) {
            break;
        }
        const lua_Integer x = position.get("x").integer();
        const lua_Integer y = position.get("y").integer();
        const std::string key = std::to_string(x) + "," + std::to_string(y);
        if (cells.get(key).isNil() && ++pendingCount_ > MaxPendingCells) {
            needsFullMap_ = true;
            pending_ = {};
            pendingCount_ = 0;
            return;
        }
        const LuaValue change = LuaValue::table(state);
        change.set("layer", name);
        change.set("x", x);
        change.set("y", y);
        change.set("tile", tile);
        change.set("autoTile", autoTile);
        cells.set(key, change);
    }
}

std::pair<bool, LuaValue> Tiles::collect(const View& view, bool forceFullMap) {
    lua_State* state = ownerRef_.state();
    bool fullMap = forceFullMap || needsFullMap_ || width_ != view.width ||
                   height_ != view.height;
    const LuaValue current = LuaValue::table(state);
    std::vector<std::pair<std::string, bool>> layout;
    for (const LuaValue& name :
         view.tilemap.method("getLayerNameList").items()) {
        const LuaValue layer = view.tilemap.method("getLayer", name);
        if (layer.isNil()) {
            throw std::runtime_error("Missing tile layer " + name.string());
        }
        if (layer != layers_.get(name) && layer != published_.get(name)) {
            fullMap = true;
        }
        current.set(name, layer);
        layout.emplace_back(name.string(),
                            layer.method("getVisible").boolean());
    }
    fullMap = fullMap || layout != layout_;
    LuaValue changes;
    if (!fullMap && pendingCount_ != 0) {
        changes = LuaValue::table(state);
        std::size_t index = 0;
        for (const auto& layer : layout) {
            const LuaValue cells = pending_.get(layer.first);
            if (!cells.isNil()) {
                for (const auto& cell : cells.entries()) {
                    changes.set(++index, cell.second);
                }
            }
        }
    }
    layout_ = std::move(layout);
    width_ = view.width;
    height_ = view.height;
    layers_ = current;
    published_ = LuaValue::table(state);
    pending_ = LuaValue::table(state);
    pendingCount_ = 0;
    needsFullMap_ = false;
    return {fullMap, std::move(changes)};
}

}  // namespace ludork::live_debug
