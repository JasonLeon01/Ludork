#include "OccupancyIndexImpl.hpp"
#include "InstanceCells.hpp"
#include <EngineState.hpp>
#include <Gameplay/ActorMapService.hpp>
#include <Gameplay/Components/InstancedSpriteComponent.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_set>

namespace ludork::global::game_map_base_impl {
namespace {

int checkedCell(double cell) {
    if (!std::isfinite(cell) || cell < std::numeric_limits<int>::min() ||
        cell >= std::numeric_limits<int>::max()) {
        throw std::invalid_argument(
            "Sprite instance position is outside the map coordinate range");
    }
    return static_cast<int>(cell);
}

int cellCoordinate(double coordinate) {
    return checkedCell(std::floor(coordinate / EngineState::CellSize));
}

bool hasBodyAt(const std::vector<sf::Vector2i>& body, sf::Vector2i cell) {
    return std::find(body.begin(), body.end(), cell) != body.end();
}

}  // namespace

sf::Vector2i instanceCell(sf::Vector2f point) {
    return {cellCoordinate(point.x), cellCoordinate(point.y)};
}

sf::IntRect instanceFootprint(sf::FloatRect bounds, sf::Vector2u size) {
    if (bounds.size.x <= 0.f || bounds.size.y <= 0.f) {
        return {};
    }
    const auto interval = [](float origin, float length, unsigned int limit) {
        int begin = cellCoordinate(origin);
        int end = checkedCell(std::ceil(static_cast<double>(origin + length) /
                                        EngineState::CellSize));
        if (limit) {
            begin = std::max(begin, 0);
            end = static_cast<int>(std::min<std::int64_t>(limit, end));
        }
        if (end <= begin) {
            return std::pair{0, 0};
        }
        if (static_cast<std::int64_t>(end) - begin >
            std::numeric_limits<int>::max()) {
            throw std::invalid_argument(
                "Sprite instance is too large for map cells");
        }
        return std::pair{begin, end - begin};
    };
    const auto x = interval(bounds.position.x, bounds.size.x, size.x);
    const auto y = interval(bounds.position.y, bounds.size.y, size.y);
    if (!x.second || !y.second) {
        return {};
    }
    return {{x.first, y.first}, {x.second, y.second}};
}

void OccupancyIndexImpl::unregisterInstances(
    Actor& actor, const std::optional<sf::Vector2u>& worldSize) {
    const auto previous = instances_.find(&actor);
    if (previous == instances_.end()) {
        return;
    }
    const auto& body = registeredOccupancyCells_.at(&actor);
    for (const auto& [key, ids] : previous->second.ids) {
        const sf::Vector2i cell{key.first, key.second};
        if (!hasBodyAt(body, cell)) {
            unregisterCell(actor, cell, worldSize);
        }
    }
    instanceCount_ -= previous->second.entries.size();
    exteriorInstances_.erase(&actor);
    instances_.erase(previous);
}

void OccupancyIndexImpl::updateInstances(
    Actor& actor, const std::optional<sf::Vector2u>& worldSize) {
    const auto component = actor.getInstancedSpriteComponent();
    if (!component) {
        if (!instances_.empty()) {
            unregisterInstances(actor, worldSize);
        }
        return;
    }
    const auto& transform = actor.getTransform();
    const auto previous = instances_.find(&actor);
    const bool rebuild = previous == instances_.end() ||
                         previous->second.component.lock() != component ||
                         previous->second.transform != transform ||
                         component->allInstancesChanged();
    if (!rebuild && component->changedInstanceIds().empty()) {
        return;
    }
    if (rebuild) {
        unregisterInstances(actor, worldSize);
    }
    InstanceOccupancy& index = instances_[&actor];
    index.component = component;
    index.transform = transform;
    const auto& body = registeredOccupancyCells_.at(&actor);
    const auto map = actor.getMap();
    const auto size = worldSize ? *worldSize
                      : map     ? map->getSize()
                                : sf::Vector2u{};
    const auto& changed =
        rebuild ? component->instanceIds() : component->changedInstanceIds();
    if (rebuild) {
        index.entries.reserve(changed.size());
    }
    const sf::Vector2f limit =
        sf::Vector2f(size) * static_cast<float>(EngineState::CellSize);
    for (std::size_t i = 0; i < changed.size(); ++i) {
        const int id = changed[i];
        const auto slot = rebuild ? std::optional<std::size_t>(i)
                                  : component->instanceIndex(id);
        const auto bounds = slot ? component->instanceBoundsAt(*slot, transform)
                                 : sf::FloatRect{};
        const bool visible = bounds.size.x > 0 && bounds.size.y > 0;
        const auto after = instanceFootprint(bounds, size);
        const auto old = rebuild ? index.entries.end() : index.entries.find(id);
        const auto before =
            old == index.entries.end() ? sf::IntRect{} : old->second.occupied;
        const auto end = bounds.position + bounds.size;
        if (visible &&
            ((size.x && (bounds.position.x < 0 || end.x > limit.x)) ||
             (size.y && (bounds.position.y < 0 || end.y > limit.y)))) {
            exteriorInstances_[&actor].insert(id);
        } else if (!rebuild && !exteriorInstances_.empty()) {
            const auto outside = exteriorInstances_.find(&actor);
            if (outside != exteriorInstances_.end() &&
                outside->second.erase(id) && outside->second.empty()) {
                exteriorInstances_.erase(outside);
            }
        }
        if (visible) {
            if (old == index.entries.end()) {
                index.entries.emplace(id,
                                      InstanceOccupancy::Entry{bounds, after});
                ++instanceCount_;
            } else {
                old->second = {bounds, after};
            }
        } else if (old != index.entries.end()) {
            index.entries.erase(old);
            --instanceCount_;
        }
        if (before == after) {
            continue;
        }
        forEachCell(before, [&](sf::Vector2i cell) {
            if (after.contains(cell)) {
                return;
            }
            const auto entry = index.ids.find({cell.x, cell.y});
            auto& ids = entry->second;
            ids.erase(std::find(ids.begin(), ids.end(), id));
            if (ids.empty()) {
                index.ids.erase(entry);
                if (!hasBodyAt(body, cell)) {
                    unregisterCell(actor, cell, worldSize);
                }
            }
        });
        forEachCell(after, [&](sf::Vector2i cell) {
            if (before.contains(cell)) {
                return;
            }
            auto& ids = index.ids[{cell.x, cell.y}];
            if (ids.empty()) {
                registerCell(actor, cell, worldSize);
            }
            if (rebuild || ids.empty() ||
                component->instanceIndex(ids.back()) < slot) {
                ids.push_back(id);
            } else {
                const auto at = std::lower_bound(
                    ids.begin(), ids.end(), *slot,
                    [&component](int existing, std::size_t order) {
                        return component->instanceIndex(existing) < order;
                    });
                ids.insert(at, id);
            }
        });
    }
    component->clearInstanceChanges();
}

const std::vector<int>& OccupancyIndexImpl::instancesAtCell(
    Actor* actor, sf::Vector2i cell) const {
    static const std::vector<int> empty;
    const auto index = instances_.find(actor);
    if (index == instances_.end()) {
        return empty;
    }
    const auto entry = index->second.ids.find({cell.x, cell.y});
    return entry == index->second.ids.end() ? empty : entry->second;
}

std::size_t OccupancyIndexImpl::actorOrder(Actor* actor) const {
    return actorOrder_.at(actor);
}

bool OccupancyIndexImpl::hasInstances() const {
    return instanceCount_ != 0;
}

void OccupancyIndexImpl::visitInstanceCandidates(
    sf::Vector2f minimum, sf::Vector2f maximum,
    const std::optional<sf::Vector2u>& worldSize, sf::Vector2u mapSize,
    const Actor* excluded, const InstanceVisitor& visit) const {
    const int left = checkedCell(
        std::ceil(static_cast<double>(minimum.x) / EngineState::CellSize) - 1);
    const int top = checkedCell(
        std::ceil(static_cast<double>(minimum.y) / EngineState::CellSize) - 1);
    const int right = cellCoordinate(maximum.x);
    const int bottom = cellCoordinate(maximum.y);
    const auto width = static_cast<std::int64_t>(right) - left + 1;
    const auto height = static_cast<std::int64_t>(bottom) - top + 1;
    if (width <= 0 || height <= 0 || !instanceCount_) {
        return;
    }
    const auto skipped = [excluded](Actor* actor) {
        return actor == excluded ||
               (excluded && excluded->getDescendantActors().contains(actor));
    };
    const auto candidate = [&](Actor* actor, int id,
                               const sf::FloatRect& bounds) {
        const auto end = bounds.position + bounds.size;
        if (bounds.position.x <= maximum.x && bounds.position.y <= maximum.y &&
            end.x >= minimum.x && end.y >= minimum.y) {
            visit(*actor, id, bounds);
        }
    };
    if (static_cast<std::uint64_t>(width) * height > instanceCount_) {
        for (const auto& [actor, index] : instances_) {
            if (!skipped(actor)) {
                for (const auto& [id, entry] : index.entries) {
                    candidate(actor, id, entry.bounds);
                }
            }
        }
        return;
    }
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const auto* actors = findActorsAtCell(x, y, worldSize);
            if (!actors) {
                continue;
            }
            for (Actor* actor : *actors) {
                if (skipped(actor)) {
                    continue;
                }
                const auto index = instances_.find(actor);
                if (index == instances_.end()) {
                    continue;
                }
                const auto cell = index->second.ids.find({x, y});
                if (cell == index->second.ids.end()) {
                    continue;
                }
                for (const int id : cell->second) {
                    const auto& entry = index->second.entries.at(id);
                    const auto first = entry.occupied.position;
                    if (x == std::max(left, first.x) &&
                        y == std::max(top, first.y)) {
                        candidate(actor, id, entry.bounds);
                    }
                }
            }
        }
    }
    if (exteriorInstances_.empty()) {
        return;
    }
    const auto extent =
        sf::Vector2f(mapSize) * static_cast<float>(EngineState::CellSize);
    if (minimum.x > 0.f && minimum.y > 0.f && maximum.x < extent.x &&
        maximum.y < extent.y) {
        return;
    }
    for (const auto& [actor, ids] : exteriorInstances_) {
        if (skipped(actor)) {
            continue;
        }
        const auto& entries = instances_.at(actor).entries;
        for (const int id : ids) {
            const auto& entry = entries.at(id);
            const auto& cells = entry.occupied;
            if (cells.size.x != 0 && cells.position.x <= right &&
                cells.position.x + cells.size.x > left &&
                cells.position.y <= bottom &&
                cells.position.y + cells.size.y > top) {
                continue;
            }
            candidate(actor, id, entry.bounds);
        }
    }
}

}  // namespace ludork::global::game_map_base_impl
