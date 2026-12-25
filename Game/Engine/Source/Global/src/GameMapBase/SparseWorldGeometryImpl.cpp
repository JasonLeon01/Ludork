#include "SparseWorldGeometryImpl.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ludork::global::game_map_base_impl {

bool rectContains(const sf::IntRect& rect, const sf::Vector2i& position) {
    const std::int64_t right = static_cast<std::int64_t>(rect.position.x) +
                               static_cast<std::int64_t>(rect.size.x);
    const std::int64_t bottom = static_cast<std::int64_t>(rect.position.y) +
                                static_cast<std::int64_t>(rect.size.y);
    return position.x >= rect.position.x && position.y >= rect.position.y &&
           static_cast<std::int64_t>(position.x) < right &&
           static_cast<std::int64_t>(position.y) < bottom;
}

bool rectsIntersect(const sf::IntRect& left, const sf::IntRect& right) {
    const std::int64_t leftRight =
        static_cast<std::int64_t>(left.position.x) + left.size.x;
    const std::int64_t leftBottom =
        static_cast<std::int64_t>(left.position.y) + left.size.y;
    const std::int64_t rightRight =
        static_cast<std::int64_t>(right.position.x) + right.size.x;
    const std::int64_t rightBottom =
        static_cast<std::int64_t>(right.position.y) + right.size.y;
    return left.position.x < rightRight && right.position.x < leftRight &&
           left.position.y < rightBottom && right.position.y < leftBottom;
}

// Sweep the placement edges, not the tile grid. In each horizontal band
// the histogram records the uninterrupted height covered at every X span.
// The stack enumerates rectangles that cannot extend left, right or up.
// Keep only those that cannot extend into the next band either.
std::vector<sf::FloatRect> coveredCameraBounds(
    const std::vector<sf::IntRect>& regions, float cellSize) {
    std::vector<int> xs, ys;
    for (const auto& rect : regions) {
        xs.push_back(rect.position.x);
        xs.push_back(rect.position.x + rect.size.x);
        ys.push_back(rect.position.y);
        ys.push_back(rect.position.y + rect.size.y);
    }
    const auto sortEdges = [](std::vector<int>& edges) {
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
    };
    sortEdges(xs);
    sortEdges(ys);

    std::vector<sf::FloatRect> bounds;
    std::vector<int> changes(xs.size()), height(xs.size());
    std::vector<std::size_t> gaps(xs.size());
    struct Bar {
        std::size_t left;
        int height;
    };
    std::vector<Bar> stack;
    for (std::size_t row = 0; row < ys.size(); ++row) {
        const int bottom = ys[row];
        for (const auto& rect : regions) {
            int delta = 0;
            if (rect.position.y == bottom) {
                delta = 1;
            } else if (rect.position.y + rect.size.y == bottom) {
                delta = -1;
            } else {
                continue;
            }
            const auto edge = [&](int x) {
                return std::lower_bound(xs.begin(), xs.end(), x) - xs.begin();
            };
            changes[edge(rect.position.x)] += delta;
            changes[edge(rect.position.x + rect.size.x)] -= delta;
        }
        int coverage = 0;
        for (std::size_t i = 0; i < xs.size(); ++i) {
            auto left = i;
            const int current = height[i];
            while (!stack.empty() && stack.back().height > current) {
                const auto bar = stack.back();
                stack.pop_back();
                left = bar.left;
                if (gaps[i] != gaps[left]) {
                    bounds.push_back({{xs[left] * cellSize,
                                       (bottom - bar.height) * cellSize},
                                      {(xs[i] - xs[left]) * cellSize,
                                       bar.height * cellSize}});
                }
            }
            if (current > 0 &&
                (stack.empty() || stack.back().height < current)) {
                stack.push_back({left, current});
            }
            coverage += changes[i];
            if (i + 1 < xs.size()) {
                gaps[i + 1] = gaps[i] + (coverage == 0);
                height[i] =
                    coverage == 0 ? 0 : current + (ys[row + 1] - bottom);
            }
        }
    }
    return bounds;
}

std::optional<sf::Vector2f> coveredCameraPosition(
    const std::vector<sf::FloatRect>& bounds, sf::Vector2f target,
    sf::Vector2f viewSize, float cellSize) {
    if (viewSize.x <= 0 || viewSize.y <= 0) {
        return std::nullopt;
    }
    if (bounds.empty()) {
        return std::nullopt;
    }
    sf::Vector2f topLeft = bounds.front().position;
    sf::Vector2f bottomRight = topLeft + bounds.front().size;
    for (const auto& b : bounds) {
        topLeft.x = std::min(topLeft.x, b.position.x);
        topLeft.y = std::min(topLeft.y, b.position.y);
        bottomRight.x = std::max(bottomRight.x, b.position.x + b.size.x);
        bottomRight.y = std::max(bottomRight.y, b.position.y + b.size.y);
    }
    auto desired = target - viewSize / 2.f;
    const auto fit = [](float point, float start, float span) {
        return span < 0 ? start + span / 2.f
                        : std::clamp(point, start, start + span);
    };
    const auto project = [&](const sf::FloatRect& rect) {
        return sf::Vector2f{
            fit(desired.x, rect.position.x, rect.size.x - viewSize.x),
            fit(desired.y, rect.position.y, rect.size.y - viewSize.y)};
    };
    desired = project({topLeft, bottomRight - topLeft});
    const auto distance = [&](const sf::Vector2f& p) {
        // The target is the top-left of a cell. A shift towards the right
        // or bottom edge leaves one cell less room before cropping it.
        const auto relative = [&](float delta, float span) {
            const float margin =
                span > 2 * cellSize && delta < 0 ? span - 2 * cellSize : span;
            return delta / margin;
        };
        const float x = relative(p.x - desired.x, viewSize.x);
        const float y = relative(p.y - desired.y, viewSize.y);
        return std::sqrt(x * x + y * y);
    };

    // Any completely covered viewport fits in a maximal rectangle. When a
    // branch is too narrow, centre just the short axis of the best fit.
    const sf::FloatRect* best = nullptr;
    sf::Vector2f position;
    float bestArea = 0, bestDistance = 0;
    bool bestContainsCell = false;
    for (const auto& rect : bounds) {
        if (!rect.contains(target)) {
            continue;
        }
        const auto candidate = project(rect);
        const float area = std::min(rect.size.x, viewSize.x) *
                           std::min(rect.size.y, viewSize.y);
        const float d = distance(candidate);
        // When straddling a seam, prefer a fit that shows the whole
        // target cell instead of just the anchor at its top left.
        const auto end = rect.position + rect.size;
        const bool containsCell =
            target.x + cellSize <= end.x && target.y + cellSize <= end.y;
        if (!best || area > bestArea ||
            (area == bestArea &&
             (containsCell != bestContainsCell ? containsCell
                                               : d < bestDistance))) {
            bestContainsCell = containsCell;
            best = &rect;
            bestArea = area;
            bestDistance = d;
            position = candidate;
        }
    }
    if (!best) {
        return std::nullopt;  // The target is in an uncovered cell.
    }
    if (bestDistance == 0 || bestArea < viewSize.x * viewSize.y) {
        return position;
    }

    // At a concave corner, nearest-point projection can jump between the
    // two arms. Approach their common viewport as the two distances tie.
    // All intermediate positions remain in the winning rectangle.
    sf::Vector2f positive, negative;
    for (const auto& rect : bounds) {
        if (&rect == best) {
            continue;
        }
        const auto shared = best->findIntersection(rect);
        if (!shared || shared->size.x < viewSize.x ||
            shared->size.y < viewSize.y) {
            continue;
        }
        const auto other = project(rect);
        if (std::abs(other.x - desired.x) >= std::abs(position.x - desired.x) &&
            std::abs(other.y - desired.y) >= std::abs(position.y - desired.y)) {
            continue;
        }
        const float reach =
            std::min(bestDistance, 2.f * bestDistance - distance(other));
        if (reach <= 0) {
            continue;
        }
        const auto delta = project(*shared) - position;
        const auto steer = [&](float amount, float length, float& high,
                               float& low) {
            high = std::max(high, std::min(amount / length, reach));
            low = std::max(low, std::min(-amount / length, reach));
        };
        steer(delta.x, viewSize.x, positive.x, negative.x);
        steer(delta.y, viewSize.y, positive.y, negative.y);
    }
    // Fade out competing junctions to avoid a snap midway between arms.
    const auto shift = [&](float high, float low) {
        float weaker = std::min(high, low);
        return weaker < bestDistance
                   ? (high - low) * bestDistance / (bestDistance - weaker)
                   : 0.f;
    };
    // The anchor is the top-left of the actor's map cell. Do not slide
    // the camera so far towards a junction that the actor leaves the view.
    const auto keepVisible = [&](float origin, float change, float anchor,
                                 float size) {
        const float lower = std::min(origin, anchor + cellSize - size);
        const float upper = std::max(origin, anchor);
        return std::clamp(origin + change * size, lower, upper);
    };
    return sf::Vector2f{keepVisible(position.x, shift(positive.x, negative.x),
                                    target.x, viewSize.x),
                        keepVisible(position.y, shift(positive.y, negative.y),
                                    target.y, viewSize.y)};
}

}  // namespace ludork::global::game_map_base_impl
