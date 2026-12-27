#include "InstancedSpriteComponentImpl.hpp"

#include <Gameplay/Actor.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>

#include <algorithm>
#include <limits>
#include <stdexcept>

InstancedSpriteComponent::InstancedSpriteComponent()
    : impl_(std::make_unique<Impl>()) {}

InstancedSpriteComponent::InstancedSpriteComponent(
    const InstancedSpriteComponent& other)
    : Component(), impl_(std::make_unique<Impl>()) {
    *this = other;
}

InstancedSpriteComponent& InstancedSpriteComponent::operator=(
    const InstancedSpriteComponent& other) {
    if (this != &other) {
        impl_->texturePath = other.impl_->texturePath;
        impl_->texture = other.impl_->texture;
        impl_->material = other.impl_->material;
        impl_->parameters = other.impl_->parameters;
        setInstances(other.impl_->instances);
    }
    return *this;
}

InstancedSpriteComponent::~InstancedSpriteComponent() = default;

std::shared_ptr<Component> InstancedSpriteComponent::clonePreset() const {
    return cloneSpritePreset();
}

std::shared_ptr<InstancedSpriteComponent>
InstancedSpriteComponent::cloneSpritePreset() const {
    return std::make_shared<InstancedSpriteComponent>(*this);
}

void InstancedSpriteComponent::attach(const std::shared_ptr<Actor>& actor) {
    if (!actor) {
        throw std::invalid_argument(
            "InstancedSpriteComponent owner must be an Actor");
    }
    if (const auto previous = impl_->owner.lock();
        previous && previous != actor) {
        throw std::invalid_argument(
            "InstancedSpriteComponent already belongs to another Actor");
    }
    impl_->owner = ludork::runtime::detail::canonicalRuntimeOwner(actor);
    impl_->changedAll = true;
}

void InstancedSpriteComponent::detach() noexcept {
    impl_->owner.reset();
    release();
}

void InstancedSpriteComponent::release() noexcept {
    impl_->batch.reset();
}

void InstancedSpriteComponent::markInstancesWritten() const {
    markInitializerWrite("instances", [](const Component& from, Component& to) {
        const auto* source =
            ludork::Cast<const InstancedSpriteComponent>(&from);
        auto* target = ludork::Cast<InstancedSpriteComponent>(&to);
        if (!source || !target) {
            return;
        }
        const Impl& old = *source->impl_;
        Impl& next = *target->impl_;
        for (const auto& instance : old.instances) {
            instance.validate(next.texture.get());
        }
        next.instances = old.instances;
        next.ids = old.ids;
        next.indices = old.indices;
        next.nextId = old.nextId;
        next.revision = old.revision;
        next.refreshAll();
    });
}

void InstancedSpriteComponent::Impl::refreshOccupancy() {
    if (!changedAll && changedIds.empty()) {
        return;
    }
    if (const auto actor = owner.lock(); actor && !actor->isDestroyed()) {
        if (const auto map = actor->getMap()) {
            map->updateActorOccupancy(*actor);
            if (changedIds.empty()) {
                return;
            }
        }
    }
    changedIds.clear();
    changedAll = true;
}

void InstancedSpriteComponent::Impl::refreshAll() {
    batch.reset();
    changedAll = true;
    changedIds.clear();
    refreshOccupancy();
}

void InstancedSpriteComponent::Impl::checkCapacity(std::size_t count) const {
    if (count > static_cast<std::size_t>(std::numeric_limits<int>::max() -
                                         nextId + 1)) {
        throw std::overflow_error("Sprite instance ID space exhausted");
    }
}

int InstancedSpriteComponent::Impl::append(const SpriteInstance& instance) {
    const auto id = static_cast<int>(nextId++);
    indices.emplace(id, instances.size());
    ids.push_back(id);
    instances.push_back(instance);
    if (!changedAll) {
        changedIds.push_back(id);
    }
    return id;
}

void InstancedSpriteComponent::Impl::updateBatch(std::size_t first,
                                                 std::size_t count) {
    if (batch && count) {
        batch->update(first, std::span<const SpriteInstance>(instances).subspan(
                                 first, count));
    }
}

bool InstancedSpriteComponent::Impl::change(std::size_t index,
                                            const SpriteInstance& instance) {
    auto& previous = instances[index];
    if (previous == instance) {
        return false;
    }
    if (!changedAll &&
        (previous.visible != instance.visible ||
         previous.position != instance.position ||
         previous.rotation != instance.rotation ||
         previous.scale != instance.scale ||
         previous.origin != instance.origin ||
         previous.textureRect.size != instance.textureRect.size)) {
        changedIds.push_back(ids[index]);
    }
    previous = instance;
    updateBatch(index, 1);
    return true;
}

const std::string& InstancedSpriteComponent::getTexture() const {
    return impl_->texturePath;
}

void InstancedSpriteComponent::setTexture(const std::string& value) {
    if (value == impl_->texturePath) {
        return;
    }
    std::shared_ptr<sf::Texture> texture;
    if (!value.empty()) {
        const auto stream = ludork::runtime::assetStore().open(value);
        texture = std::make_shared<sf::Texture>();
        if (!texture->loadFromStream(*stream)) {
            throw std::runtime_error("Failed to load sprite atlas: " + value);
        }
        for (const auto& instance : impl_->instances) {
            instance.validate(texture.get());
        }
    }
    impl_->texturePath = value;
    impl_->texture = std::move(texture);
    impl_->refreshAll();
}

const std::string& InstancedSpriteComponent::getMaterial() const {
    return impl_->material;
}

void InstancedSpriteComponent::setMaterial(const std::string& value) {
    if (value == impl_->material) {
        return;
    }
    auto material = ludork::engine::materials::MaterialResource::load(value);
    impl_->material = value;
    impl_->parameters.clear();
    if (impl_->batch) {
        impl_->batch->materialResource = std::move(material);
        impl_->batch->materialParameters.clear();
    }
}

RuntimeData::Map InstancedSpriteComponent::getMaterialParameters() const {
    return impl_->parameters;
}

void InstancedSpriteComponent::setMaterialParameters(
    const RuntimeData::Map& values) {
    ludork::engine::materials::MaterialResource::load(impl_->material)
        ->validateParameters(values);
    impl_->parameters = values;
    if (impl_->batch) {
        impl_->batch->materialParameters = values;
    }
}

std::vector<SpriteInstance> InstancedSpriteComponent::getInstances() const {
    return impl_->instances;
}

void InstancedSpriteComponent::setInstances(
    const std::vector<SpriteInstance>& values) {
    impl_->checkCapacity(values.size());
    for (const auto& value : values) {
        value.validate(impl_->texture.get());
    }
    if (!impl_->instances.empty() || !values.empty()) {
        ++impl_->revision;
    }
    impl_->instances.clear();
    impl_->ids.clear();
    impl_->indices.clear();
    impl_->instances.reserve(values.size());
    impl_->ids.reserve(values.size());
    impl_->indices.reserve(values.size());
    impl_->changedAll = true;
    for (const auto& value : values) {
        impl_->append(value);
    }
    impl_->refreshAll();
}

std::int64_t InstancedSpriteComponent::getInstanceRevision() const {
    return impl_->revision;
}

int InstancedSpriteComponent::getInstanceCount() const {
    return static_cast<int>(impl_->instances.size());
}

std::vector<int> InstancedSpriteComponent::getInstanceIds() const {
    return impl_->ids;
}

int InstancedSpriteComponent::getInstanceIdAt(int index) const {
    return index >= 0 && index < getInstanceCount() ? impl_->ids[index] : 0;
}

int InstancedSpriteComponent::getInstanceIndex(int id) const {
    const auto slot = instanceIndex(id);
    return slot ? static_cast<int>(*slot) : -1;
}

bool InstancedSpriteComponent::moveInstance(int id, int index) {
    const int from = getInstanceIndex(id);
    if (from < 0 || index < 0 || index >= getInstanceCount()) {
        return false;
    }
    if (from == index) {
        return true;
    }
    const int first = std::min(from, index);
    const int last = std::max(from, index);
    const auto move = [first, last, from](auto& items) {
        const auto begin = items.begin() + first;
        const auto end = items.begin() + last + 1;
        std::rotate(begin, from == first ? begin + 1 : end - 1, end);
    };
    move(impl_->ids);
    move(impl_->instances);
    for (int i = first; i <= last; ++i) {
        impl_->indices.at(impl_->ids[i]) = static_cast<std::size_t>(i);
    }
    ++impl_->revision;
    impl_->updateBatch(first, last - first + 1);
    impl_->changedAll = true;
    impl_->changedIds.clear();
    impl_->refreshOccupancy();
    markInstancesWritten();
    return true;
}

const std::vector<int>& InstancedSpriteComponent::instanceIds() const {
    return impl_->ids;
}

std::optional<std::size_t> InstancedSpriteComponent::instanceIndex(
    int id) const {
    const auto found = impl_->indices.find(id);
    if (found == impl_->indices.end()) {
        return std::nullopt;
    }
    return found->second;
}

sf::FloatRect InstancedSpriteComponent::instanceBoundsAt(
    std::size_t index, const sf::Transform& transform) const {
    return impl_->bounds(index, transform);
}

bool InstancedSpriteComponent::isInstanceValid(int id) const {
    return impl_->indices.contains(id);
}

SpriteInstance InstancedSpriteComponent::getInstance(int id) const {
    const auto it = impl_->indices.find(id);
    if (it == impl_->indices.end()) {
        throw std::out_of_range("Unknown sprite instance ID: " +
                                std::to_string(id));
    }
    return impl_->instances[it->second];
}

int InstancedSpriteComponent::addInstance(const SpriteInstance& instance) {
    impl_->checkCapacity(1);
    instance.validate(impl_->texture.get());
    const int id = impl_->append(instance);
    ++impl_->revision;
    if (impl_->batch) {
        impl_->batch->resize(impl_->instances.size());
        impl_->updateBatch(impl_->instances.size() - 1, 1);
    }
    impl_->refreshOccupancy();
    markInstancesWritten();
    return id;
}

std::vector<int> InstancedSpriteComponent::addInstances(
    const std::vector<SpriteInstance>& instances) {
    impl_->checkCapacity(instances.size());
    for (const auto& instance : instances) {
        instance.validate(impl_->texture.get());
    }
    const auto first = impl_->instances.size();
    for (const auto& instance : instances) {
        impl_->append(instance);
    }
    if (!instances.empty()) {
        ++impl_->revision;
    }
    if (impl_->batch) {
        impl_->batch->resize(impl_->instances.size());
        impl_->updateBatch(first, instances.size());
    }
    impl_->refreshOccupancy();
    if (!instances.empty()) {
        markInstancesWritten();
    }
    return {impl_->ids.begin() + static_cast<std::ptrdiff_t>(first),
            impl_->ids.end()};
}

bool InstancedSpriteComponent::updateInstance(int id,
                                              const SpriteInstance& instance) {
    const auto found = impl_->indices.find(id);
    if (found == impl_->indices.end()) {
        return false;
    }
    instance.validate(impl_->texture.get());
    if (impl_->change(found->second, instance)) {
        ++impl_->revision;
        impl_->refreshOccupancy();
        markInstancesWritten();
    }
    return true;
}

bool InstancedSpriteComponent::updateInstances(
    const std::vector<int>& ids, const std::vector<SpriteInstance>& instances) {
    if (ids.size() != instances.size()) {
        throw std::invalid_argument(
            "Sprite instance ID and value counts must match");
    }
    std::unordered_set<int> seen;
    std::vector<std::size_t> slots;
    slots.reserve(ids.size());
    for (std::size_t i = 0; i < ids.size(); ++i) {
        auto slot = instanceIndex(ids[i]);
        if (!slot || !seen.insert(ids[i]).second) {
            return false;
        }
        slots.push_back(*slot);
        instances[i].validate(impl_->texture.get());
    }
    bool changed = false;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        changed |= impl_->change(slots[i], instances[i]);
    }
    if (changed) {
        ++impl_->revision;
        impl_->refreshOccupancy();
        markInstancesWritten();
    }
    return true;
}

bool InstancedSpriteComponent::removeInstance(int id) {
    return removeInstances({id});
}

bool InstancedSpriteComponent::removeInstances(const std::vector<int>& ids) {
    if (ids.empty()) {
        return true;
    }
    std::unordered_set<int> removed;
    std::size_t first = impl_->ids.size();
    for (const int id : ids) {
        const auto it = impl_->indices.find(id);
        if (it == impl_->indices.end() || !removed.insert(id).second) {
            return false;
        }
        first = std::min(first, it->second);
    }
    std::size_t write = first;
    for (std::size_t read = first; read < impl_->ids.size(); ++read) {
        const int id = impl_->ids[read];
        if (removed.contains(id)) {
            impl_->indices.erase(id);
            if (!impl_->changedAll) {
                impl_->changedIds.push_back(id);
            }
        } else {
            impl_->ids[write] = id;
            impl_->instances[write] = impl_->instances[read];
            impl_->indices.at(id) = write++;
        }
    }
    ++impl_->revision;
    impl_->ids.resize(write);
    impl_->instances.resize(write);
    if (impl_->batch) {
        impl_->batch->resize(write);
        impl_->updateBatch(first, write - first);
    }
    impl_->refreshOccupancy();
    markInstancesWritten();
    return true;
}

void InstancedSpriteComponent::clearInstances() {
    setInstances({});
    markInstancesWritten();
}

const std::vector<int>& InstancedSpriteComponent::changedInstanceIds() const {
    return impl_->changedIds;
}

bool InstancedSpriteComponent::allInstancesChanged() const {
    return impl_->changedAll;
}

void InstancedSpriteComponent::clearInstanceChanges() {
    impl_->changedAll = false;
    impl_->changedIds.clear();
}

std::shared_ptr<InstancedSpriteBatch>
InstancedSpriteComponent::drawableBatch() {
    if (!impl_->texture || impl_->instances.empty()) {
        return nullptr;
    }
    if (!impl_->batch) {
        auto batch = std::make_shared<InstancedSpriteBatch>();
        batch->texture = impl_->texture;
        batch->materialResource =
            ludork::engine::materials::MaterialResource::load(impl_->material);
        batch->materialParameters = impl_->parameters;
        batch->reset(impl_->instances);
        impl_->batch = std::move(batch);
    }
    return impl_->batch;
}

template <typename T>
bool InstancedSpriteComponent::setField(int id, T SpriteInstance::* field,
                                        T value) {
    const auto it = impl_->indices.find(id);
    if (it == impl_->indices.end()) {
        return false;
    }
    auto instance = impl_->instances[it->second];
    instance.*field = value;
    instance.validate(impl_->texture.get());
    if (impl_->change(it->second, instance)) {
        ++impl_->revision;
        impl_->refreshOccupancy();
        markInstancesWritten();
    }
    return true;
}

bool InstancedSpriteComponent::setInstancePosition(int id,
                                                   sf::Vector2f position) {
    return setField(id, &SpriteInstance::position, position);
}

bool InstancedSpriteComponent::setInstanceRotation(int id, float rotation) {
    return setField(id, &SpriteInstance::rotation, rotation);
}

bool InstancedSpriteComponent::setInstanceScale(int id, sf::Vector2f scale) {
    return setField(id, &SpriteInstance::scale, scale);
}

bool InstancedSpriteComponent::setInstanceOrigin(int id, sf::Vector2f origin) {
    return setField(id, &SpriteInstance::origin, origin);
}

bool InstancedSpriteComponent::setInstanceTextureRect(int id,
                                                      sf::IntRect rect) {
    return setField(id, &SpriteInstance::textureRect, rect);
}

bool InstancedSpriteComponent::setInstanceColor(int id, sf::Color color) {
    return setField(id, &SpriteInstance::color, color);
}

bool InstancedSpriteComponent::setInstanceVisible(int id, bool visible) {
    return setField(id, &SpriteInstance::visible, visible);
}
