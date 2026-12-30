#pragma once

#include "GridPointHash.hpp"
#include <Gameplay/Actor.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <array>
#include <memory>
#include <functional>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <cstddef>
#include <optional>
#include <utility>

class InstanceOccupancyProvider;

namespace ludork::global::game_map_base_impl {

class OccupancyIndexImpl {
public:
    using IntPair = std::pair<int, int>;
    static constexpr int OccupancyPageSize = 32;
    std::size_t getSparseOccupancyPageCount() const;
    static int getOccupancyPageCoordinate(int value);
    static int getOccupancyPageOffset(int value);
    static IntPair getOccupancyPageKey(int x, int y);
    static std::size_t getOccupancyPageCellIndex(int x, int y);
    void clearActorOccupancy();
    void syncActors(const std::vector<Actor*>& orderedActors,
                    const std::optional<sf::Vector2u>& worldSize);
    void refreshActors(const std::optional<sf::Vector2u>& worldSize);
    void updateActorOccupancy(Actor& actor,
                              const std::optional<sf::Vector2u>& worldSize);
    const std::vector<sf::Vector2i>* registeredCells(Actor* actor) const;
    const std::vector<Actor*>* findActorsAtCell(
        int x, int y, const std::optional<sf::Vector2u>& worldSize) const;
    const std::vector<int>& instancesAtCell(Actor* actor,
                                            sf::Vector2i cell) const;
    using InstanceVisitor =
        std::function<void(Actor&, int, const sf::FloatRect&)>;
    void visitInstanceCandidates(sf::Vector2f minimum, sf::Vector2f maximum,
                                 const std::optional<sf::Vector2u>& worldSize,
                                 sf::Vector2u mapSize, const Actor* excluded,
                                 const InstanceVisitor& visit) const;
    std::size_t actorOrder(Actor* actor) const;
    bool hasInstances() const;
    std::vector<Actor*> getActorsInRangeImpl(
        int x, int y, int radius, const Actor* excludedActor,
        const std::optional<sf::Vector2u>& worldSize) const;
    void unregisterActorOccupancy(Actor& actor,
                                  const std::optional<sf::Vector2u>& worldSize);

private:
    struct SparseOccupancyPage {
        std::array<std::vector<Actor*>, OccupancyPageSize * OccupancyPageSize>
            cells;
        std::size_t occupiedCellCount = 0;
    };
    struct InstanceOccupancy {
        std::weak_ptr<InstanceOccupancyProvider> source;
        sf::Transform transform;
        struct Entry {
            sf::FloatRect bounds;
            sf::IntRect occupied;
        };
        std::unordered_map<int, Entry> entries;
        std::unordered_map<IntPair, std::vector<int>, GridPointHash> ids;
    };
    void updateInstances(Actor& actor,
                         const std::optional<sf::Vector2u>& worldSize);
    void unregisterInstances(Actor& actor,
                             const std::optional<sf::Vector2u>& worldSize);
    void registerCell(Actor& actor, sf::Vector2i cell,
                      const std::optional<sf::Vector2u>& worldSize);
    void unregisterCell(Actor& actor, sf::Vector2i cell,
                        const std::optional<sf::Vector2u>& worldSize);
    void insertActorInCell(std::vector<Actor*>& actors, Actor& actor);
    void reorderActorCells(const std::vector<Actor*>& actors,
                           const std::optional<sf::Vector2u>& worldSize);
    std::vector<Actor*> activeActors_;
    std::unordered_map<Actor*, std::size_t> actorOrder_;
    std::unordered_map<IntPair, std::vector<Actor*>, GridPointHash>
        occupancyMap_;
    std::unordered_map<IntPair, SparseOccupancyPage, GridPointHash>
        sparseOccupancyPages_;
    std::unordered_map<Actor*, std::vector<sf::Vector2i>>
        registeredOccupancyCells_;
    std::unordered_map<Actor*, InstanceOccupancy> instances_;
    std::unordered_map<Actor*, std::unordered_set<int>> exteriorInstances_;
    std::size_t instanceCount_ = 0;
};
}  // namespace ludork::global::game_map_base_impl
