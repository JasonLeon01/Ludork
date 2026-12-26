#pragma once

#include "LuaValue.hpp"

#include <LuaGlue/Value.hpp>

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ludork::live_debug {

void registerBlueprintDebugReaders(lua_State* state, std::string_view module);
LuaValue blueprintDebugActor(const LuaValue& owner);
bool blueprintDebugActorDestroyed(const LuaValue& actor);

class BlueprintDebugValues {
public:
    static bool isPropagation(const LuaValue& error, const LuaValue& previous);
    static std::string errorMessage(const LuaValue& error, bool filtered);
    LuaValue capture(const LuaValue& trace, std::size_t& remainingBytes,
                     bool filterInstances);
    LuaValue expand(lua_Integer frameId, lua_Integer reference,
                    lua_Integer cursor);
    void clear() noexcept;

private:
    struct Frame {
        LuaValue trace;
        LuaValue actor;
        LuaValue game;
        std::vector<std::pair<std::string, LuaValue>> native;
        bool filterInstances{};
        LuaValue rows;
        std::size_t bytes{};
    };

    enum class Section {
        Input,
        Output,
        Parameters,
        Locals,
        Attributes,
        Native,
        Game,
        OtherInputs,
        OtherOutputs,
        End
    };

    struct Position {
        Section section{};
        LuaValue key;
        std::size_t index{};
        bool nils{};
    };

    struct Cursor {
        Position start;
        std::map<std::size_t, lua_Integer> children;
        lua_Integer next{};
    };

    struct Reference {
        lua_Integer frame{};
        lua_Integer parent{};
        LuaValue target;
        const void* identity{};
        std::map<lua_Integer, Cursor> pages;
    };

    struct Page {
        struct Preview {
            std::array<const void*, 3> path{};
            int remaining = 64;
            bool expandable{};
            bool actor{};

            std::string render(const lua_glue::Object& value,
                               std::size_t depth = 0);
        };
        BlueprintDebugValues& owner;
        lua_Integer frameId;
        Frame& frame;
        lua_Integer parent;
        Cursor& cursor;
        std::size_t& remaining;
        lua_State* state = frame.trace.state();
        int array = pushArray(state);
        Position position = cursor.start;
        std::size_t count{};
        std::size_t scanned{};

        static int pushArray(lua_State* state);
        static std::string itemName(const lua_glue::Object& key);
        bool full() const;
        void append(const char* scope, const std::string& name,
                    const std::string& summary, int node, int pin,
                    lua_Integer reference, bool unevaluated = false);
        lua_Integer child(const lua_glue::Object& value, const void* identity);
        void add(const char* scope, const std::string& name,
                 const lua_glue::Object& value, int node = -1, int pin = -1);
        bool packed(const lua_glue::Table& values, const char* scope, int node,
                    const lua_glue::Table& names = {});
        bool nodeValues(const lua_glue::Table& nodes, const char* scope,
                        int node);
        bool pins(const lua_glue::Table& nodes, const char* scope, int current);
        bool fields(const char* scope, const lua_glue::Object& source,
                    bool rawTable = false);
        bool native();
        bool root();
        bool stringParts(const lua_glue::Object& target);
        bool contents(const LuaValue& value);
    };
    lua_Integer serial_{};
    std::map<lua_Integer, Frame> frames_;
    std::map<lua_Integer, Reference> references_;
};

}  // namespace ludork::live_debug
