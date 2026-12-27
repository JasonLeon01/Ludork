#pragma once

#include <Runtime/RuntimeData.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <Runtime/RuntimeValue.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

class Component;

class ComponentRuntimeCache {
public:
    struct Definition {
        std::string name;
        std::string type;
        RuntimeData::Map attrs;
        int classSlot = 0;
        int valuesSlot = 0;
        std::shared_ptr<Component> preset;
        bool script = false;
        bool passValues = true;
        bool instancedSprite = false;
        std::vector<std::string> scriptFields;
        std::vector<std::string> nilFields;
    };
    struct Entry {
        std::vector<Definition> definitions;
        std::size_t firstLocal = 0;
        int overridesSlot = 0;
        int nextSlot = 1;
        bool initialized = false;
    };
    class Lease {
    public:
        explicit Lease(const RuntimeValue& key);
        ~Lease();
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        std::vector<Definition>& definitions() {
            return entry_->definitions;
        }
        void load(const RuntimeValue& classType);
        void loadBlueprint(const Lease& parent, const RuntimeValue& components,
                           const RuntimeValue& overrides);
        bool initialized() const noexcept;
        void complete() noexcept;
        int store(const RuntimeValue& value);
        RuntimeValue value(int slot) const;

    private:
        void inherit(const Lease& base, std::size_t first);
        ludork::runtime::RuntimeScope scope_;
        int stackBase_;
        int cacheIndex_ = 0;
        int keyIndex_ = 0;
        int userdataIndex_ = 0;
        Entry* entry_ = nullptr;
    };
    void bindInstances(const RuntimeValue& owner,
                       RuntimeValue::Array instances) const;
    void clear(lua_State* state) const noexcept;
};
ComponentRuntimeCache& componentRuntimeCache();
