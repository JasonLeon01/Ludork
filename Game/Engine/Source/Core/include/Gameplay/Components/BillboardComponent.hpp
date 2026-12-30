#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Gameplay/OverlayRenderSource.hpp>
#include <Runtime/Components/Component.hpp>

#include <cstdint>
#include <vector>

class Actor;

BIND_CLASS(table_init = true, meta(UniqueComponent = true))
class LUDORK_ENGINE_API BillboardComponent : public Component,
                                             public OverlayRenderSource {
public:
    LUDORK_CAST_DERIVED(BillboardComponent, Component, OverlayRenderSource)

    BIND_CLASS(copyable = true, table_init = true)
    struct BillboardItem {
        BIND_PROPERTY(meta(DropBox = {"text", "image"}))
        std::string kind = "text";

        BIND_PROPERTY(meta(Rely = {source = "kind", op = "==", value = "text"}))
        std::string text = "";

        BIND_PROPERTY(meta(Rely = {source = "kind", op = "==", value = "text"}))
        unsigned int fontSize = 12;

        BIND_PROPERTY(default = {255, 255, 255, 255},
                      meta(Rely = {source = "kind", op = "==", value = "text"}))
        sf::Color color = sf::Color::White;

        BIND_PROPERTY(meta(Rely = {source = "kind", op = "==", value = "image"},
                           PathVars = "/Game/Assets",
                           PathFilter = "*.png *.jpg *.jpeg *.bmp"))
        std::string image = "";

        bool operator==(const BillboardItem& other) const = default;
    };

    BIND_INIT()
    BillboardComponent();
    BillboardComponent(const BillboardComponent& other);
    BillboardComponent& operator=(const BillboardComponent& other);
    ~BillboardComponent() override;

    BIND_METHOD(metadata = false)
    RuntimeValue::Array onAttach(const RuntimeIdentityPtr& owner) override;

    BIND_METHOD(property = "items", setter = "setItems", default = {})
    const std::vector<BillboardItem>& getItems() const;
    void setItems(const std::vector<BillboardItem>& values);

    BIND_METHOD(metadata = false)
    int getItemCount() const;

    BIND_METHOD(metadata = false)
    std::int64_t getItemRevision() const;

    /// Return the transient item ID at a zero-based index, or 0.
    BIND_METHOD(metadata = false)
    int getItemIdAt(int index) const;

    /// Return the zero-based index, or -1 for an unknown ID.
    BIND_METHOD(metadata = false)
    int getItemIndex(int id) const;

    BIND_METHOD(metadata = false)
    BillboardItem getItem(int id) const;

    BIND_METHOD(metadata = false)
    int addItem(const BillboardItem& item);

    BIND_METHOD(metadata = false)
    bool updateItem(int id, const BillboardItem& item);

    BIND_METHOD(metadata = false)
    bool removeItem(int id);

    BIND_METHOD(metadata = false)
    bool moveItem(int id, int index);

    BIND_PROPERTY()
    float showRange = 128.0f;

    float displayRange() const override {
        return showRange;
    }
    void update(Actor& owner, float deltaTime, bool presentationVisible,
                bool inRange) override;
    void draw(Actor& owner, sf::RenderTarget& target,
              sf::RenderStates states) override;
    void release() noexcept override;

private:
    void markItemsWritten() const;
    std::vector<BillboardItem> items_;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::weak_ptr<Actor> owner_;
};
