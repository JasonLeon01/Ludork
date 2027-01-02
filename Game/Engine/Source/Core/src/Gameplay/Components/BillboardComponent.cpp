#include "BillboardComponentImpl.hpp"

#include <EngineDataProviders.hpp>
#include <Gameplay/Actor.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/SfString.hpp>
#include <UI/UiResources.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

constexpr float TransitionDuration = 0.35f;
constexpr std::array<const char*, 4> CurveKeys{
    "Global/BillboardYIn", "Global/BillboardAlphaIn", "Global/BillboardYOut",
    "Global/BillboardAlphaOut"};

float transitionValue(const Curve& curve, float elapsed, float initial) {
    const float correction = initial - curve.evaluate(0.0f);
    return curve.evaluate(elapsed) +
           correction * (1.0f - elapsed / TransitionDuration);
}

}  // namespace

BillboardComponent::BillboardComponent() : impl_(std::make_unique<Impl>()) {}

BillboardComponent::BillboardComponent(const BillboardComponent& other)
    : Component(), showRange(other.showRange), impl_(std::make_unique<Impl>()) {
    setItems(other.items_);
}

BillboardComponent& BillboardComponent::operator=(
    const BillboardComponent& other) {
    if (this != &other) {
        release();
        setItems(other.items_);
        showRange = other.showRange;
    }
    return *this;
}

BillboardComponent::~BillboardComponent() = default;

const std::vector<BillboardComponent::BillboardItem>&
BillboardComponent::getItems() const {
    return items_;
}

void BillboardComponent::setItems(const std::vector<BillboardItem>& values) {
    if (values.empty() && items_.empty()) {
        return;
    }
    if (values.size() >
        static_cast<std::size_t>(std::numeric_limits<int>::max() -
                                 impl_->nextId + 1)) {
        throw std::overflow_error("Billboard item ID space exhausted");
    }
    impl_->ids.reserve(values.size());
    items_ = values;
    impl_->ids.resize(values.size());
    for (int& id : impl_->ids) {
        id = static_cast<int>(impl_->nextId++);
    }
    ++impl_->revision;
}

int BillboardComponent::getItemCount() const {
    return static_cast<int>(items_.size());
}

std::int64_t BillboardComponent::getItemRevision() const {
    return impl_->revision;
}

int BillboardComponent::getItemIdAt(int index) const {
    return index >= 0 && index < getItemCount() ? impl_->ids[index] : 0;
}

int BillboardComponent::getItemIndex(int id) const {
    const auto it = std::find(impl_->ids.begin(), impl_->ids.end(), id);
    return it == impl_->ids.end() ? -1
                                  : static_cast<int>(it - impl_->ids.begin());
}

BillboardComponent::BillboardItem BillboardComponent::getItem(int id) const {
    const auto slot = getItemIndex(id);
    if (slot < 0) {
        throw std::out_of_range("Unknown billboard item ID");
    }
    return items_[slot];
}

void BillboardComponent::markItemsWritten() const {
    markInitializerWrite("items", [](const Component& from, Component& to) {
        const auto* source = ludork::Cast<const BillboardComponent>(&from);
        auto* target = ludork::Cast<BillboardComponent>(&to);
        if (!source || !target) {
            return;
        }
        target->items_ = source->items_;
        target->impl_->ids = source->impl_->ids;
        target->impl_->nextId = source->impl_->nextId;
        target->impl_->revision = source->impl_->revision;
    });
}

int BillboardComponent::addItem(const BillboardItem& item) {
    if (impl_->nextId > std::numeric_limits<int>::max()) {
        throw std::overflow_error("Billboard item ID space exhausted");
    }
    const int id = static_cast<int>(impl_->nextId);
    impl_->ids.reserve(items_.size() + 1);
    items_.push_back(item);
    impl_->ids.push_back(id);
    ++impl_->nextId;
    ++impl_->revision;
    markItemsWritten();
    return id;
}

bool BillboardComponent::updateItem(int id, const BillboardItem& item) {
    const auto slot = getItemIndex(id);
    if (slot < 0) {
        return false;
    }
    if (items_[slot] != item) {
        items_[slot] = item;
        ++impl_->revision;
        markItemsWritten();
    }
    return true;
}

bool BillboardComponent::removeItem(int id) {
    const auto slot = getItemIndex(id);
    if (slot < 0) {
        return false;
    }
    items_.erase(items_.begin() + slot);
    impl_->ids.erase(impl_->ids.begin() + slot);
    ++impl_->revision;
    markItemsWritten();
    return true;
}

bool BillboardComponent::moveItem(int id, int index) {
    const int from = getItemIndex(id);
    if (from < 0 || index < 0 || index >= getItemCount()) {
        return false;
    }
    if (from != index) {
        const auto move = [from, index](auto& items) {
            const auto begin = items.begin() + std::min(from, index);
            const auto end = items.begin() + std::max(from, index) + 1;
            std::rotate(begin, from < index ? begin + 1 : end - 1, end);
        };
        move(items_);
        move(impl_->ids);
        ++impl_->revision;
        markItemsWritten();
    }
    return true;
}

RuntimeValue::Array BillboardComponent::onAttach(
    const RuntimeIdentityPtr& owner) {
    Component::onAttach(owner);
    const std::shared_ptr<Actor> actor = ludork::Cast<Actor>(
        ludork::runtime::reference::object(RuntimeValue(owner)));
    if (actor == nullptr) {
        throw std::invalid_argument(
            "BillboardComponent owner must be an Actor");
    }
    if (owner_.lock() != actor) {
        release();
    }
    owner_ = ludork::runtime::detail::canonicalRuntimeOwner(actor);
    // The first visible label can be on another floor. Prepare its font
    // size without building any off-screen visuals or loading their images.
    for (const BillboardItem& item : items_) {
        if (item.kind == "text" && !item.text.empty()) {
            uiResources().retainDefaultFontLayout(std::max(1u, item.fontSize));
            break;
        }
    }
    return {};
}

void BillboardComponent::update(Actor& owner, float deltaTime,
                                bool presentationVisible, bool inRange) {
    if (!std::isfinite(showRange) || showRange < 0.0f ||
        !std::isfinite(deltaTime) || deltaTime < 0.0f) {
        throw std::invalid_argument(
            "Billboard range and delta time must be finite and nonnegative");
    }
    if (!presentationVisible || owner.isDestroyed() ||
        !owner.isVisibleInHierarchy() || owner_.lock().get() != &owner ||
        items_.empty()) {
        impl_->reset();
        return;
    }
    if (inRange || impl_->targetVisible || impl_->transitioning) {
        impl_->refresh(items_);
        impl_->loadCurves();
    }
    impl_->advance(deltaTime, inRange);
}

void BillboardComponent::draw(Actor& owner, sf::RenderTarget& target,
                              sf::RenderStates states) {
    if (owner.isDestroyed() || !owner.isVisibleInHierarchy() ||
        owner_.lock().get() != &owner || impl_->alpha <= 0.0f) {
        return;
    }
    const sf::FloatRect bounds = owner.getGlobalBounds();
    impl_->draw(target, states,
                {bounds.position.x + bounds.size.x * 0.5f, bounds.position.y});
}

void BillboardComponent::release() noexcept {
    impl_->reset();
    impl_->visuals.clear();
    impl_->cachedItems.clear();
    impl_->font.reset();
    impl_->curves = {};
    impl_->height = 0.0f;
}

void BillboardComponent::Impl::refresh(
    const std::vector<BillboardItem>& items) {
    const std::shared_ptr<sf::Font>& currentFont =
        uiResources().getDefaultFont();
    if (cachedItems == items && font == currentFont) {
        return;
    }
    std::vector<ItemVisual> rebuilt;
    float totalHeight = 0.0f;
    for (const BillboardItem& item : items) {
        ItemVisual visual;
        if (item.kind == "text") {
            if (item.text.empty()) {
                continue;
            }
            if (currentFont == nullptr) {
                throw std::runtime_error(
                    "Billboard text requires the system font");
            }
            visual.text = std::make_unique<sf::Text>(
                *currentFont, ludork::runtime::toSfString(item.text),
                std::max(1u, item.fontSize));
            visual.text->setLineAlignment(sf::Text::LineAlignment::Center);
            visual.color = item.color;
            visual.bounds = visual.text->getLocalBounds();
            uiResources().retainDefaultFontLayout(
                visual.text->getCharacterSize());
        } else if (item.kind == "image") {
            if (item.image.empty()) {
                continue;
            }
            std::unique_ptr<ludork::runtime::AssetInputStream> stream =
                ludork::runtime::assetStore().open(item.image);
            visual.texture = std::make_shared<sf::Texture>();
            if (!visual.texture->loadFromStream(*stream)) {
                throw std::runtime_error("Failed to load Billboard image: " +
                                         item.image);
            }
            visual.sprite = std::make_unique<sf::Sprite>(*visual.texture);
            visual.bounds = visual.sprite->getLocalBounds();
        } else {
            throw std::invalid_argument("Unsupported Billboard item kind: " +
                                        item.kind);
        }
        totalHeight += visual.bounds.size.y;
        rebuilt.push_back(std::move(visual));
    }
    visuals = std::move(rebuilt);
    cachedItems = items;
    font = currentFont;
    height = totalHeight;
}

void BillboardComponent::Impl::loadCurves() {
    for (std::size_t index = 0; index < curves.size(); ++index) {
        if (curves[index] == nullptr) {
            curves[index] = EngineDataProviders::curve(CurveKeys[index]);
            if (curves[index] == nullptr || curves[index]->isEmpty()) {
                throw std::runtime_error(
                    std::string("Billboard curve is missing or empty: ") +
                    CurveKeys[index]);
            }
        }
    }
}

void BillboardComponent::Impl::reset() noexcept {
    targetVisible = false;
    transitioning = false;
    elapsed = 0.0f;
    alpha = 0.0f;
    y = 16.0f;
}

void BillboardComponent::Impl::advance(float deltaTime, bool inRange) {
    if (targetVisible != inRange) {
        if (!transitioning && !targetVisible) {
            y = curves[0]->evaluate(0.0f);
        }
        initialY = y;
        initialAlpha = alpha;
        elapsed = 0.0f;
        transitioning = true;
        targetVisible = inRange;
    }
    if (!transitioning) {
        return;
    }
    elapsed = std::min(TransitionDuration, elapsed + deltaTime);
    const std::size_t index = targetVisible ? 0 : 2;
    y = transitionValue(*curves[index], elapsed, initialY);
    alpha =
        std::clamp(transitionValue(*curves[index + 1], elapsed, initialAlpha),
                   0.0f, 255.0f);
    if (elapsed >= TransitionDuration) {
        transitioning = false;
        alpha = targetVisible ? 255.0f : 0.0f;
        if (targetVisible) {
            y = 0.0f;
        }
    }
}

void BillboardComponent::Impl::draw(sf::RenderTarget& target,
                                    sf::RenderStates states,
                                    sf::Vector2f head) {
    float top = head.y + y - height;
    for (ItemVisual& visual : visuals) {
        const sf::Vector2f position{visual.text != nullptr
                                        ? head.x
                                        : head.x - visual.bounds.size.x * 0.5f -
                                              visual.bounds.position.x,
                                    top - visual.bounds.position.y};
        sf::Color color = visual.color;
        color.a =
            static_cast<std::uint8_t>(std::lround(color.a * alpha / 255.0f));
        if (visual.text != nullptr) {
            visual.text->setPosition(position);
            visual.text->setFillColor(color);
            target.draw(*visual.text, states);
        } else {
            visual.sprite->setPosition(position);
            visual.sprite->setColor(color);
            target.draw(*visual.sprite, states);
        }
        top += visual.bounds.size.y;
    }
}
