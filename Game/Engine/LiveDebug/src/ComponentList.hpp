#pragma once

#include "LuaValue.hpp"

#include <string>
#include <string_view>

namespace ludork::live_debug {

class ComponentList {
public:
    static bool supports(const LuaValue& component, std::string_view member);
    ComponentList(const LuaValue& component, std::string_view member);
    LuaValue summary() const;
    LuaValue handle(const LuaValue& request) const;

private:
    int count() const;
    int indexOf(int id) const;
    int idAt(int index) const;
    LuaValue get(int id) const;
    LuaValue record(const LuaValue& item) const;
    void edit(int id, const LuaValue& request) const;
    int change(const std::string& operation, const LuaValue& request) const;
    LuaValue component_;
    bool sprites_;
};

}  // namespace ludork::live_debug
