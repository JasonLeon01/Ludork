#include "GpuRibbonImpl.hpp"
#include "GpuTrackImpl.hpp"
#include <Runtime/Graphics/EmitterRibbon.hpp>
#include <Runtime/Graphics/GpuEmitterCurveLayout.hpp>
#include <SFML/Graphics/Glsl.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ludork::runtime::graphics {
namespace {

constexpr float DistanceEpsilon = 0.0001f;
constexpr float MaximumArcDegrees = 5.f;
constexpr std::size_t CurveIntervals = emitter_curve_layout::SampleCount - 1;

sf::Vector2f unit(sf::Vector2f direction) {
    const float length = direction.length();
    return length > DistanceEpsilon ? direction / length : sf::Vector2f{};
}

sf::Vector2f radial(float degrees) {
    const float angle = sf::degrees(degrees).asRadians();
    return {std::cos(angle), std::sin(angle)};
}

sf::Vector2f transformDirection(const sf::Transform& pose,
                                sf::Vector2f direction) {
    const float* matrix = pose.getMatrix();
    return {matrix[0] * direction.x + matrix[4] * direction.y,
            matrix[1] * direction.x + matrix[5] * direction.y};
}

float segmentRandom(std::uint32_t seed, std::uint32_t segment) {
    std::uint32_t value = seed + segment * 0x9e3779b9u;
    value = (value ^ (value >> 16)) * 0x7feb352du;
    value = (value ^ (value >> 15)) * 0x846ca68bu;
    value ^= value >> 16;
    return static_cast<float>(value >> 8) / 16777216.f;
}

sf::Glsl::Vec4 rgba(const std::array<float, 4>& value) {
    return {value[0], value[1], value[2], value[3]};
}

}  // namespace

GpuRibbonImpl::GpuRibbonImpl(const GpuEmitterConfiguration::Track& definition)
    : track_(definition),
      ribbon_(*definition.ribbon),
      points_(ribbon_.maxPoints) {
    if (ribbon_.type == EmitterRibbon::Type::Arc) {
        prepareArc();
    }
}

void GpuRibbonImpl::reset() {
    first_ = count_ = connections_ = 0;
    segment_ = 0;
    breakTrail();
    time_ = 0.f;
    vertices_.clear();
    dirty_ = true;
    uploaded_ = false;
}

void GpuRibbonImpl::breakTrail() {
    disconnected_ = true;
    previousPose_.reset();
    previousScale_ = {1.f, 1.f};
}

std::size_t GpuRibbonImpl::pointCount() const {
    return count_;
}

bool GpuRibbonImpl::drawable() const {
    return connections_ != 0 && ribbon_.width > 0.f;
}

GpuRibbonImpl::Point& GpuRibbonImpl::point(std::size_t index) {
    return points_[(first_ + index) % points_.size()];
}

void GpuRibbonImpl::removeOldest() {
    if (count_ > 1 && point(0).segment == point(1).segment) {
        --connections_;
    }
    first_ = (first_ + 1) % points_.size();
    --count_;
}

void GpuRibbonImpl::append(Point sample, std::uint32_t seed) {
    if (count_ && !disconnected_) {
        Point& last = point(count_ - 1);
        const float distance = ((sample.origin - last.origin) +
                                (sample.arcOffset - last.arcOffset))
                                   .length();
        if (distance <= DistanceEpsilon) {
            last.time = sample.time;
            return;
        }
        sample.colourRandom = last.colourRandom;
        sample.distance = last.distance + distance;
        ++connections_;
    } else {
        ++segment_;
        sample.colourRandom = segmentRandom(seed, segment_);
        disconnected_ = false;
    }
    sample.segment = segment_;
    if (count_ == points_.size()) {
        removeOldest();
    }
    point(count_++) = sample;
}

double GpuRibbonImpl::curve(double t, std::size_t component) const {
    namespace layout = emitter_curve_layout;
    const auto channel =
        layout::DragRow * layout::ComponentsPerTexel + component;
    const double x = std::clamp(t, 0., 1.) * CurveIntervals;
    const auto left = static_cast<std::size_t>(x);
    const auto right = std::min(left + 1, layout::SampleCount - 1);
    return std::lerp(track_.curveSamples[layout::sampleIndex(channel, left)],
                     track_.curveSamples[layout::sampleIndex(channel, right)],
                     x - static_cast<double>(left));
}

void GpuRibbonImpl::sampleTrail(float time, const sf::Transform& pose,
                                std::uint32_t seed) {
    Point sample{};
    sample.origin = pose.transformPoint({});
    sample.time = time;
    if (count_ && !disconnected_) {
        const Point& last = point(count_ - 1);
        const sf::Vector2f delta = sample.origin - last.origin;
        const float distance = delta.length();
        if (ribbon_.breakDistance > 0.f && distance > ribbon_.breakDistance) {
            breakTrail();
        } else if (distance < ribbon_.minDistance &&
                   time - last.time < ribbon_.maxInterval) {
            return;
        } else if (count_ > 1 && distance > DistanceEpsilon) {
            const Point& before = point(count_ - 2);
            if (before.segment == last.segment &&
                unit(last.origin - before.origin).dot(delta) <
                    -0.98f * distance) {
                Point pivot = last;
                breakTrail();
                append(pivot, seed);
                point(count_ - 1).colourRandom = pivot.colourRandom;
            }
        }
    }
    sample.axisX = transformDirection(pose, {1, 0});
    sample.axisY = transformDirection(pose, {0, 1});
    append(sample, seed);
}

void GpuRibbonImpl::prepareArc() {
    double lastPhase = 0;
    double raw = curve(0, 3);
    double last = std::clamp(raw, 0., 1.);
    int direction = 0;
    const auto visit = [&](double phase, double value) {
        const int next = (value > last) - (value < last);
        if (lastPhase > 0 && direction != next) {
            arcTurns_.push_back(lastPhase);
        }
        direction = next;
        cycleTravel_ += std::abs(value - last);
        lastPhase = phase;
        last = value;
    };
    for (std::size_t index = 1; index <= CurveIntervals; ++index) {
        const double phase = static_cast<double>(index) / CurveIntervals;
        const double value = curve(phase, 3);
        // Clipping an overshoot can introduce a plateau inside a LUT cell.
        const auto crossing = [&](double level) {
            if (std::min(raw, value) < level && level < std::max(raw, value)) {
                visit((index - 1 + (level - raw) / (value - raw)) /
                          CurveIntervals,
                      level);
            }
        };
        crossing(raw < value ? 0. : 1.);
        crossing(raw < value ? 1. : 0.);
        visit(phase, std::clamp(value, 0., 1.));
        raw = value;
    }
    cycleTravel_ *=
        std::abs(static_cast<double>(ribbon_.endAngle) - ribbon_.startAngle);
}

double GpuRibbonImpl::arcAngle(double phase) const {
    return std::lerp(static_cast<double>(ribbon_.startAngle),
                     static_cast<double>(ribbon_.endAngle),
                     std::clamp(curve(phase, 3), 0., 1.));
}

double GpuRibbonImpl::arcPhase(double start, double end, double a, double b,
                               double hostRate, double fraction) const {
    const double guess = std::lerp(start, end, fraction);
    if (a == b ||
        std::abs(arcAngle(guess) - std::lerp(a, b, fraction)) < 1e-5) {
        return guess;
    }
    // Within a monotone run the combined angular travel is piecewise linear.
    // Locate the target cell first, then invert its slope exactly.
    const auto travel = [&](double phase) {
        return std::abs(arcAngle(phase) - a) + hostRate * (phase - start);
    };
    const double target =
        (std::abs(b - a) + hostRate * (end - start)) * fraction;
    auto left = static_cast<std::size_t>(std::floor(start * CurveIntervals));
    auto right = static_cast<std::size_t>(std::ceil(end * CurveIntervals));
    while (right > left + 1) {
        const auto mid = (left + right) / 2;
        if (travel(static_cast<double>(mid) / CurveIntervals) < target) {
            left = mid;
        } else {
            right = mid;
        }
    }
    const double lo =
        std::max(start, static_cast<double>(left) / CurveIntervals);
    const double hi =
        std::min(end, static_cast<double>(right) / CurveIntervals);
    const double lower = travel(lo);
    const double span = travel(hi) - lower;
    return span > 0
               ? std::lerp(lo, hi, std::clamp((target - lower) / span, 0., 1.))
               : hi;
}

void GpuRibbonImpl::sampleArc(float previous, float current,
                              const sf::Transform& pose,
                              sf::Vector2f shapeScale, std::uint32_t seed) {
    const double duration = track_.duration;
    const auto elapsed = [&](float clock) {
        const double value =
            std::max(0.0, static_cast<double>(clock) - track_.delay);
        const double boundary = std::round(value / duration) * duration;
        // A fixed step rounded to float can straddle an exact loop boundary.
        return static_cast<float>(boundary + track_.delay) == clock ? boundary
                                                                    : value;
    };
    const double from = elapsed(previous);
    const double to = elapsed(current);
    if (to <= from || (!track_.loop && from >= duration)) {
        return;
    }
    const double firstCycle = std::floor(from / duration);
    const double lastCycle =
        track_.loop ? std::max(firstCycle, std::ceil(to / duration) - 1) : 0;
    const float mid = ribbon_.startAngle * 0.5f + ribbon_.endAngle * 0.5f;
    double cycleBudget = static_cast<double>(points_.size());
    if (lastCycle > firstCycle + 2) {
        const double steps =
            std::max(1.0, std::ceil(cycleTravel_ / MaximumArcDegrees));
        cycleBudget = std::ceil(cycleBudget / steps) + 2;
    }
    const auto cycles =
        static_cast<int>(std::min(lastCycle - firstCycle + 1, cycleBudget));
    const sf::Transform& endPose =
        track_.world ? pose : sf::Transform::Identity;
    const sf::Transform& beginPose = previousPose_ ? *previousPose_ : endPose;
    float hostSweep = 0;
    if (beginPose != endPose) {
        for (sf::Vector2f axis : {sf::Vector2f(1, 0), sf::Vector2f(0, 1)}) {
            const auto a = transformDirection(beginPose, axis);
            const auto b = transformDirection(endPose, axis);
            if (a.lengthSquared() > 0 && b.lengthSquared() > 0) {
                hostSweep =
                    std::max(hostSweep, std::abs(a.angleTo(b).asDegrees()));
            }
        }
    }
    const auto centre = radial(mid);
    const auto add = [&](float angle, double time) {
        const float progress =
            static_cast<float>((time - previous) / (current - previous));
        const sf::Transform transform =
            GpuTrackImpl::interpolateHost(beginPose, endPose, progress);
        const auto scale =
            previousPose_
                ? previousScale_ + (shapeScale - previousScale_) * progress
                : shapeScale;
        Point sample{};
        sample.time = static_cast<float>(time);
        const auto outward = radial(angle);
        sample.origin = transform.transformPoint({});
        sample.arcOffset = transformDirection(
            transform,
            (outward - centre).componentWiseMul(scale) * ribbon_.radius);
        sample.axisX = transformDirection(transform, outward);
        append(sample, seed);
    };

    const double hostRate = hostSweep * duration / (current - previous);
    const double budget = MaximumArcDegrees * points_.size();
    bool trim = !arcTurns_.empty() && cycleTravel_ > budget &&
                ribbon_.uvMode == EmitterRibbon::UvMode::Stretch &&
                beginPose == endPose &&
                (!previousPose_ || shapeScale == previousScale_);
    if (trim) {
        // Only skip points that must be evicted. A run of at least 5 degrees
        // has chords of at least 2.5 degrees. Bound their length below even
        // under nonuniform scale, so duplicate rejection cannot erase them.
        const auto x = transformDirection(endPose, {shapeScale.x, 0});
        const auto y = transformDirection(endPose, {0, shapeScale.y});
        trim = ribbon_.radius * std::abs(x.cross(y)) >
               64.f * DistanceEpsilon * (x.length() + y.length());
    }
    for (int index = cycles - 1; index >= 0; --index) {
        const double cycleStart = (lastCycle - index) * duration;
        double start = std::max(0., (from - cycleStart) / duration);
        const double finish = std::min(1., (to - cycleStart) / duration);
        if (start >= finish) {
            continue;
        }
        const auto sample = [&](double phase, double angle) {
            add(static_cast<float>(angle),
                cycleStart + phase * duration + track_.delay);
        };
        if (start == 0.) {
            disconnected_ = true;
        }
        auto turn = std::upper_bound(arcTurns_.begin(), arcTurns_.end(), start);
        const double originalStart = start;
        if (trim) {
            auto cursor = std::lower_bound(turn, arcTurns_.end(), finish);
            double remaining = budget;
            double angle = arcAngle(finish);
            while (cursor != turn) {
                const double previousAngle = arcAngle(*--cursor);
                const double span = std::abs(angle - previousAngle);
                if (span >= MaximumArcDegrees) {
                    remaining -= span;
                    if (remaining <= 0) {
                        start = *cursor;
                        turn = cursor + 1;
                        break;
                    }
                }
                angle = previousAngle;
            }
        }
        double a = arcAngle(start);
        if (!count_ || disconnected_ || start != originalStart) {
            sample(start, a);
        }
        while (start < finish) {
            const double end =
                turn != arcTurns_.end() ? std::min(finish, *turn++) : finish;
            const double b = arcAngle(end);
            const double travel = std::abs(b - a) + hostRate * (end - start);
            const double steps =
                std::max(1.0, std::ceil(travel / MaximumArcDegrees));
            const int kept = static_cast<int>(
                std::min(steps, static_cast<double>(points_.size())));
            for (int part = kept - 1; part > 0; --part) {
                const double phase =
                    arcPhase(start, end, a, b, hostRate, 1.0 - part / steps);
                sample(phase, arcAngle(phase));
            }
            sample(end, b);
            start = end;
            a = b;
        }
    }
}

void GpuRibbonImpl::step(float previous, float current,
                         const sf::Transform& pose, sf::Vector2f shapeScale,
                         std::uint32_t seed, bool draining) {
    time_ = current;
    dirty_ = true;
    if (!draining) {
        if (ribbon_.type == EmitterRibbon::Type::Arc) {
            sampleArc(previous, current, pose, shapeScale, seed);
            previousPose_ = track_.world ? pose : sf::Transform::Identity;
            previousScale_ = shapeScale;
        } else if (current >= track_.delay &&
                   (track_.loop || previous < track_.delay + track_.duration)) {
            sampleTrail(track_.loop
                            ? current
                            : std::min(current, track_.delay + track_.duration),
                        pose, seed);
        }
    }
    while (count_ && time_ - point(0).time >= ribbon_.tailTime) {
        removeOldest();
    }
}

sf::Transform GpuRibbonImpl::drawTransform(const sf::Transform& pose) const {
    return track_.world || ribbon_.type == EmitterRibbon::Type::Trail
               ? sf::Transform::Identity
               : pose;
}

void GpuRibbonImpl::strip(std::size_t first, std::size_t end, float sizeScale) {
    const auto position = [&](std::size_t index) {
        const auto& sample = point(index);
        return sample.origin + sample.arcOffset * sizeScale;
    };
    const bool arc = ribbon_.type == EmitterRibbon::Type::Arc;
    const double start = point(first).distance;
    const double length = std::max(point(end - 1).distance - start,
                                   static_cast<double>(DistanceEpsilon));
    const double repeatScale = (arc ? sizeScale : 1.f) / ribbon_.repeatLength;
    const double repeatOrigin = std::floor(start * repeatScale);
    sf::Vector2f incoming;
    for (std::size_t index = first; index < end; ++index) {
        const auto& sample = point(index);
        const sf::Vector2f centre = position(index);
        const auto outgoing =
            index + 1 < end ? unit(position(index + 1) - centre) : incoming;
        if (index == first) {
            incoming = outgoing;
        }
        sf::Vector2f tangent = unit(incoming + outgoing);
        if (tangent == sf::Vector2f{}) {
            tangent = outgoing;
        }
        sf::Vector2f normal = sample.axisX;
        if (!arc) {
            normal = tangent.perpendicular();
            const float scale =
                std::hypot(sample.axisX.dot(normal), sample.axisY.dot(normal));
            normal *= scale / std::max(0.5f, tangent.dot(outgoing));
        }
        incoming = outgoing;
        const float u = static_cast<float>(
            ribbon_.uvMode == EmitterRibbon::UvMode::Repeat
                ? sample.distance * repeatScale - repeatOrigin
                : (sample.distance - start) / length);
        const float age =
            std::clamp((time_ - sample.time) / ribbon_.tailTime, 0.f, 1.f);
        Vertex vertex{
            centre, normal, tangent, age, u, -1.f, sample.colourRandom};
        if (index == first && !vertices_.empty()) {
            // Duplicate the endpoints so the strip joins consist entirely of
            // degenerate triangles.
            vertices_.push_back(vertices_.back());
            vertices_.push_back(vertex);
        }
        vertices_.push_back(vertex);
        vertex.side = 1.f;
        vertices_.push_back(vertex);
    }
}

void GpuRibbonImpl::build(float sizeScale) {
    if (!dirty_ && sizeScale == geometryScale_) {
        return;
    }
    vertices_.clear();
    vertices_.reserve(3 * points_.size());
    for (std::size_t first = 0; first < count_;) {
        std::size_t end = first + 1;
        while (end < count_ && point(first).segment == point(end).segment) {
            ++end;
        }
        if (end - first > 1) {
            strip(first, end, sizeScale);
        }
        first = end;
    }
    geometryScale_ = sizeScale;
    dirty_ = false;
    uploaded_ = false;
}

void GpuRibbonImpl::configure(sf::Shader& shader, float sizeScale,
                              bool distortion) const {
    shader.setUniform("uHalfWidth",
                      0.5f * ribbon_.width * sizeScale *
                          (distortion ? ribbon_.distortionWidth : 1.f));
    shader.setUniform("uInnerColour", rgba(ribbon_.innerColour));
    shader.setUniform("uOuterColour", rgba(ribbon_.outerColour));
    shader.setUniform("uColourMin", rgba(track_.colourMin));
    shader.setUniform("uColourMax", rgba(track_.colourMax));
    shader.setUniform(
        "uRepeat", ribbon_.uvMode == EmitterRibbon::UvMode::Repeat ? 1.f : 0.f);
    shader.setUniform("uSoftness", ribbon_.softness);
    if (distortion) {
        shader.setUniform("uTime", time_);
    } else {
        shader.setUniform("uHasImage", track_.texture.empty() ? 0.f : 1.f);
    }
}

void GpuRibbonImpl::draw(sf::rhi::Device& device, sf::rhi::RenderTarget& target,
                         const sf::rhi::TargetState& state,
                         const sf::rhi::DrawSettings& settings,
                         float sizeScale) {
    build(sizeScale);
    if (vertices_.empty()) {
        return;
    }
    if (!buffer_) {
        // Two vertices per point and two per gap. Each visible segment contains
        // at least two points.
        buffer_ = device.createBuffer((3 * points_.size() - 2) * sizeof(Vertex),
                                      sf::rhi::BufferUsage::Dynamic);
    }
    if (!uploaded_) {
        if (!buffer_ || !buffer_->upload(vertices_.data(),
                                         vertices_.size() * sizeof(Vertex))) {
            throw std::runtime_error("Cannot upload GPU ribbon vertices");
        }
        uploaded_ = true;
    }
    if (!target.commands().drawVertices(
            state, {{buffer_, 0}}, 0, vertices_.size(), 1,
            sf::PrimitiveType::TriangleStrip, settings)) {
        throw std::runtime_error("GPU ribbon drawing submission failed");
    }
}

void GpuRibbonImpl::drawGuides(sf::RenderTarget& target,
                               const sf::Transform& pose, float sizeScale) {
    build(sizeScale);
    const sf::Transform transform = drawTransform(pose);
    std::vector<sf::Vertex> lines;
    const auto line = [&](sf::Vector2f a, sf::Vector2f b, sf::Color colour) {
        lines.push_back({a, colour});
        lines.push_back({b, colour});
    };
    const bool distortionOnly = track_.distortion &&
                                track_.distortion->enabled &&
                                track_.distortion->distortionOnly;
    const float halfWidth = 0.5f * sizeScale * ribbon_.width *
                            (distortionOnly ? ribbon_.distortionWidth : 1.f);
    const auto boundary = [&](const Vertex& vertex) {
        return vertex.normal *
               (halfWidth *
                std::max(0.f, static_cast<float>(curve(vertex.age, 2))));
    };
    for (std::size_t i = 2; i + 1 < vertices_.size(); i += 2) {
        if (vertices_[i].side > 0.f || vertices_[i - 2].side > 0.f) {
            continue;
        }
        const auto& vertex = vertices_[i];
        const auto centre = transform.transformPoint(vertex.centre);
        const auto& previous = vertices_[i - 2];
        line(transform.transformPoint(previous.centre), centre,
             sf::Color::Cyan);
        for (float side : {-1.f, 1.f}) {
            line(transform.transformPoint(previous.centre +
                                          boundary(previous) * side),
                 transform.transformPoint(vertex.centre +
                                          boundary(vertex) * side),
                 sf::Color(120, 255, 160));
        }
    }
    for (std::size_t index = 0; index < count_; ++index) {
        const auto& sample = point(index);
        const auto centre = transform.transformPoint(
            sample.origin + sample.arcOffset * sizeScale);
        line(centre - sf::Vector2f(1.5f, 0), centre + sf::Vector2f(1.5f, 0),
             sf::Color::Yellow);
        line(centre - sf::Vector2f(0, 1.5f), centre + sf::Vector2f(0, 1.5f),
             sf::Color::Yellow);
    }
    if (!lines.empty()) {
        target.draw(lines.data(), lines.size(), sf::PrimitiveType::Lines);
    }
}

}  // namespace ludork::runtime::graphics
