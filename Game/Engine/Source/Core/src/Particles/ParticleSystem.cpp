#include "ParticleSystemImpl.hpp"
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>

#include <array>
#include <stdexcept>

namespace {
constexpr std::size_t verticesPerParticle = 6;
}

ParticleSystem::ParticleSystem() : impl_(std::make_unique<Impl>()) {}
ParticleSystem::~ParticleSystem() = default;

ParticleSystem::Impl::Group::Group(const sf::Texture& source)
    : texture(&source) {}

ParticleSystem::Impl::Group& ParticleSystem::Impl::groupFor(
    const std::string& path) {
    const auto existing = groups.find(path);
    if (existing != groups.end()) {
        return existing->second;
    }
    auto cached = textures.find(path);
    if (cached == textures.end()) {
        auto stream = ludork::runtime::assetStore().open(path);
        auto texture = std::make_unique<sf::Texture>();
        if (!texture->loadFromStream(*stream)) {
            throw std::runtime_error("Failed to load particle texture: " +
                                     path);
        }
        cached = textures.emplace(path, std::move(texture)).first;
    }
    return groups.try_emplace(path, *cached->second).first->second;
}

void ParticleSystem::Impl::Group::updateQuad(std::size_t index,
                                             const ParticleInfo& info) {
    const sf::Vector2u size = texture->getSize();
    const sf::Vector2f half(size / 2u);
    sf::Transform transform;
    transform.translate(info.position);
    transform.rotate(info.rotation);
    transform.scale(info.scale);
    const sf::Vertex tl{
        transform.transformPoint({-half.x, -half.y}), info.color, {0, 0}};
    const sf::Vertex tr{transform.transformPoint({half.x, -half.y}),
                        info.color,
                        {static_cast<float>(size.x), 0}};
    const sf::Vertex br{transform.transformPoint({half.x, half.y}), info.color,
                        sf::Vector2f(size)};
    const sf::Vertex bl{transform.transformPoint({-half.x, half.y}),
                        info.color,
                        {0, static_cast<float>(size.y)}};
    const std::array quad{tl, tr, br, tl, br, bl};
    std::copy(quad.begin(), quad.end(), &vertices[index * verticesPerParticle]);
}

void ParticleSystem::Impl::Group::compact() {
    if (particles.nextIndex == particles.ordered.size()) {
        return;
    }
    std::size_t index = 0;
    for (auto& entry : particles.ordered) {
        if (index != entry.index) {
            std::copy_n(&vertices[entry.index * verticesPerParticle],
                        verticesPerParticle,
                        &vertices[index * verticesPerParticle]);
            entry.index = index;
        }
        ++index;
    }
    particles.nextIndex = index;
    vertices.resize(index * verticesPerParticle);
}

void ParticleSystem::addParticle(const std::shared_ptr<Particle>& particle) {
    const auto parent = weak_from_this().lock();
    assert(particle && parent);
    if (!particle || !parent) {
        return;
    }
    Impl::Group& group = impl_->groupFor(particle->resourcePath);
    const std::size_t index = group.particles.nextIndex;
    group.vertices.resize((index + 1) * verticesPerParticle);
    group.updateQuad(index, particle->info);
    group.particles.add(particle);
    particle->setParent(parent);
}

void ParticleSystem::addText(const std::shared_ptr<TextParticle>& text) {
    const auto parent = weak_from_this().lock();
    assert(text && parent);
    if (!text || !parent) {
        return;
    }
    impl_->texts.add(text);
    text->setParent(parent);
}

void ParticleSystem::clear() {
    const auto detach = [this](const auto& entries) {
        for (const auto& entry : entries.ordered) {
            if (entry.particle->getParent().get() == this) {
                entry.particle->setParent(nullptr);
            }
        }
    };
    for (const auto& [path, group] : impl_->groups) {
        detach(group.particles);
    }
    detach(impl_->texts);
    impl_->dirty.clear();
    impl_->groups.clear();
    impl_->textures.clear();
    impl_->texts = {};
}

void ParticleSystem::Impl::remove(
    std::unordered_map<std::string, Group>::iterator group,
    Entries<Particle>::Iterator entry) {
    Particle* particle = entry->particle.get();
    auto& particles = group->second.particles;
    if (particles.lookup.count(particle) == 1) {
        dirty.erase(particle);
    }
    particles.remove(entry);
    if (particles.ordered.empty()) {
        groups.erase(group);
    }
}

void ParticleSystem::removeParticle(Particle* particle) {
    assert(particle);
    if (!particle) {
        return;
    }
    const auto group = impl_->groups.find(particle->resourcePath);
    assert(group != impl_->groups.end());
    if (group != impl_->groups.end()) {
        auto& particles = group->second.particles;
        const auto entry = particles.find(particle);
        assert(entry != particles.ordered.end());
        if (entry != particles.ordered.end()) {
            impl_->remove(group, entry);
        }
    }
}

void ParticleSystem::removeText(TextParticle* text) {
    auto& texts = impl_->texts;
    const auto entry = texts.find(text);
    assert(entry != texts.ordered.end());
    if (entry != texts.ordered.end()) {
        texts.remove(entry);
    }
}

void ParticleSystem::removeParticleAt(const std::string& resourcePath,
                                      int index) {
    const auto group = impl_->groups.find(resourcePath);
    assert(group != impl_->groups.end());
    if (group == impl_->groups.end()) {
        return;
    }
    auto& entries = group->second.particles.ordered;
    const auto count = static_cast<std::ptrdiff_t>(entries.size());
    assert(index >= 0 && index < count);
    if (index >= 0 && index < count) {
        const auto entry = index < count / 2
                               ? std::next(entries.begin(), index)
                               : std::prev(entries.end(), count - index);
        impl_->remove(group, entry);
    }
}

void ParticleSystem::addUpdateFlag(Particle* particle) {
    if (particle != nullptr) {
        const auto group = impl_->groups.find(particle->resourcePath);
        if (group != impl_->groups.end() &&
            group->second.particles.lookup.contains(particle)) {
            impl_->dirty.insert(particle);
        }
    }
}

void ParticleSystem::updateParticlesInfo() {
    for (Particle* particle : impl_->dirty) {
        const auto group = impl_->groups.find(particle->resourcePath);
        if (group != impl_->groups.end()) {
            auto& particles = group->second.particles;
            const auto entry = particles.find(particle);
            if (entry != particles.ordered.end()) {
                group->second.updateQuad(entry->index, particle->info);
            }
        }
    }
}

void ParticleSystem::Impl::tick(ParticleSystem& owner,
                                void (ParticleBase::*phase)(float),
                                float delta) {
    std::vector<std::shared_ptr<ParticleBase>> snapshot;
    for (const auto& [path, group] : groups) {
        for (const auto& entry : group.particles.ordered) {
            snapshot.push_back(entry.particle);
        }
    }
    const auto run = [&](std::size_t first) {
        for (; first < snapshot.size(); ++first) {
            const auto& particle = snapshot[first];
            if (particle->getParent().get() == &owner) {
                ((*particle).*phase)(delta);
            }
        }
    };
    run(0);
    const std::size_t firstText = snapshot.size();
    for (const auto& entry : texts.ordered) {
        snapshot.push_back(entry.particle);
    }
    run(firstText);
}

void ParticleSystem::onTick(float deltaTime) {
    impl_->tick(*this, &ParticleBase::onTick, deltaTime);
    updateParticlesInfo();
    impl_->dirty.clear();
    for (auto& [path, group] : impl_->groups) {
        group.compact();
    }
}

void ParticleSystem::onLateTick(float deltaTime) {
    impl_->tick(*this, &ParticleBase::onLateTick, deltaTime);
}

void ParticleSystem::onFixedTick(float fixedDelta) {
    impl_->tick(*this, &ParticleBase::onFixedTick, fixedDelta);
}

void ParticleSystem::draw(sf::RenderTarget& target,
                          sf::RenderStates states) const {
    const sf::Texture* originalTexture = states.texture;
    for (auto& [path, group] : impl_->groups) {
        group.compact();
        states.texture = group.texture;
        target.draw(group.vertices, states);
    }
    states.texture = originalTexture;
    for (const auto& entry : impl_->texts.ordered) {
        target.draw(*entry.particle, states);
    }
}
