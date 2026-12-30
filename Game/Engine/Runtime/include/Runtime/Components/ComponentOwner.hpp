#pragma once

#include <Runtime/Components/Component.hpp>
#include <Runtime/RuntimeObject.hpp>
#include <RuntimeApi.hpp>

#include <memory>
#include <vector>

class LUDORK_RUNTIME_API ComponentOwner : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(ComponentOwner, RuntimeObject)

    void initializeComponents();
    void attachComponents();

protected:
    const std::vector<std::shared_ptr<Component>>& components() const;
    virtual void validateComponents(
        const std::vector<std::shared_ptr<Component>>&) const {}
    virtual void onComponentsInitialized() = 0;

private:
    std::vector<std::shared_ptr<Component>> components_;
    bool initialized_ = false;
    bool attached_ = false;
};
