#pragma once

#include <Particles/ParticleSystem.hpp>

#include <algorithm>
#include <cassert>
#include <iterator>
#include <list>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct ParticleSystem::Impl {
    template <typename T>
    struct Entries {
        struct Entry {
            std::shared_ptr<T> particle;
            std::size_t index;
        };
        using Iterator = typename std::list<Entry>::iterator;

        std::list<Entry> ordered;
        std::unordered_multimap<T*, Iterator> lookup;
        std::size_t nextIndex = 0;

        void add(const std::shared_ptr<T>& particle) {
            auto entry = ordered.insert(ordered.end(), {particle, nextIndex++});
            lookup.emplace(particle.get(), entry);
        }

        Iterator find(T* particle) {
            const auto [first, end] = lookup.equal_range(particle);
            if (first == end) {
                return ordered.end();
            }
            return std::min_element(first, end,
                                    [](const auto& a, const auto& b) {
                                        return a.second->index <
                                               b.second->index;
                                    })
                ->second;
        }

        void remove(Iterator entry) {
            const auto [first, end] = lookup.equal_range(entry->particle.get());
            const auto found =
                std::find_if(first, end, [entry](const auto& item) {
                    return item.second == entry;
                });
            assert(found != end);
            lookup.erase(found);
            entry->particle->setParent(nullptr);
            ordered.erase(entry);
        }
    };

    struct Group {
        Entries<Particle> particles;
        sf::VertexArray vertices{sf::PrimitiveType::Triangles};
        const sf::Texture* texture;

        explicit Group(const sf::Texture& source);
        void updateQuad(std::size_t index, const ParticleInfo& info);
        void compact();
    };

    std::unordered_map<std::string, std::unique_ptr<sf::Texture>> textures;
    std::unordered_map<std::string, Group> groups;
    Entries<TextParticle> texts;
    std::unordered_set<Particle*> dirty;

    Group& groupFor(const std::string& path);
    void remove(std::unordered_map<std::string, Group>::iterator group,
                Entries<Particle>::Iterator entry);
    void tick(ParticleSystem& owner, void (ParticleBase::*phase)(float),
              float delta);
};
