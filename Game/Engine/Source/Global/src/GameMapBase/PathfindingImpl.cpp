#include "PathfindingImpl.hpp"
#include "GridPointHash.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace ludork::global::game_map_base_impl {

std::vector<GridPoint> findPath(const GridPoint& start, const GridPoint& goal,
                                unsigned int width, unsigned int height,
                                const std::vector<GridPoint>& excludedAnchors,
                                const TransitionPredicate& transitionPassable) {
    using Score = std::int64_t;
    struct Node {
        Score distance;
        GridPoint parent;
    };
    const auto heuristic = [&goal](const GridPoint& point) -> Score {
        return std::abs(Score(point.first) - goal.first) +
               std::abs(Score(point.second) - goal.second);
    };
    static constexpr GridPoint directions[] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    std::unordered_set<GridPoint, GridPointHash> excluded;
    excluded.reserve(excludedAnchors.size());
    excluded.insert(excludedAnchors.begin(), excludedAnchors.end());

    std::unordered_map<GridPoint, Node, GridPointHash> visited;
    visited.emplace(start, Node{0, start});
    using QueueNode = std::pair<Score, GridPoint>;
    std::priority_queue<QueueNode, std::vector<QueueNode>,
                        std::greater<QueueNode>>
        openQueue;
    openQueue.emplace(heuristic(start), start);
    while (!openQueue.empty()) {
        const auto [score, current] = openQueue.top();
        openQueue.pop();
        const Score distance = visited.at(current).distance;
        if (score != distance + heuristic(current)) {
            continue;
        }
        if (current == goal) {
            std::vector<GridPoint> path;
            for (GridPoint cursor = goal; cursor != start;
                 cursor = visited.at(cursor).parent) {
                path.push_back(cursor);
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        for (const auto& [dx, dy] : directions) {
            const Score x = Score(current.first) + dx;
            const Score y = Score(current.second) + dy;
            if (x < 0 || y < 0 || x >= width || y >= height ||
                x > std::numeric_limits<int>::max() ||
                y > std::numeric_limits<int>::max()) {
                continue;
            }
            const GridPoint next{static_cast<int>(x), static_cast<int>(y)};
            const auto previous = visited.find(next);
            const Score tentative = distance + 1;
            if ((previous != visited.end() &&
                 previous->second.distance <= tentative) ||
                excluded.contains(next)) {
                continue;
            }
            if (!transitionPassable(current.first, current.second, next.first,
                                    next.second)) {
                continue;
            }
            if (previous == visited.end()) {
                visited.emplace(next, Node{tentative, current});
            } else {
                previous->second = {tentative, current};
            }
            openQueue.emplace(tentative + heuristic(next), next);
        }
    }
    return {};
}

}  // namespace ludork::global::game_map_base_impl
