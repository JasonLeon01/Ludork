#include <Emitters/Emitter.hpp>
#include "EmitterImpl.hpp"
#include "EmitterConfigurationCompiler.hpp"
#include <Emitters/EmitterResource.hpp>
#include <UnicodeText.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace {
constexpr std::size_t MaximumSoundsPerAdvance = 16;
constexpr double SoundTimeTolerance = 1e-7;

void collectSounds(const std::vector<EmitterSoundTrack>& tracks,
                   double previous, double current,
                   std::vector<std::string>& sounds) {
    struct Hit {
        double time;
        std::size_t track;
        std::size_t event;
        double occurrences;
    };
    std::array<Hit, MaximumSoundsPerAdvance> hits;
    std::size_t size = 0;
    double total = 0;
    const auto authorOrder = [](const Hit& a, const Hit& b) {
        return std::tie(a.track, a.event) < std::tie(b.track, b.event);
    };
    const auto lessImportant = [&](const Hit& a, const Hit& b) {
        return a.time == b.time ? authorOrder(b, a) : a.time < b.time;
    };

    // Count by cycle index. Keep just the latest hit of each authored event
    // until we know whether the entire interval fits the playback budget.
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto& track = tracks[i];
        if (!track.enabled) {
            continue;
        }
        const double period = track.loopPeriod;
        for (std::size_t j = 0; j < track.events.size(); ++j) {
            const double start = track.events[j].time;
            const auto countThrough = [&](double time) {
                const double elapsed = time + SoundTimeTolerance - start;
                if (elapsed < 0) {
                    return 0.0;
                }
                return period == 0 ? 1.0 : std::floor(elapsed / period) + 1;
            };
            const double end = countThrough(current);
            const double count =
                end - (previous > 0 ? countThrough(previous) : 0);
            if (count <= 0) {
                continue;
            }
            total += count;
            const Hit hit{start + (end - 1) * period, i, j, count};
            if (size < hits.size()) {
                hits[size++] = hit;
            } else {
                auto& oldest =
                    *std::min_element(hits.begin(), hits.end(), lessImportant);
                if (lessImportant(oldest, hit)) {
                    oldest = hit;
                }
            }
        }
    }
    if (total <= MaximumSoundsPerAdvance) {
        const auto distinct = size;
        for (std::size_t index = 0; index < distinct; ++index) {
            const auto& hit = hits[index];
            const double period = tracks[hit.track].loopPeriod;
            for (std::size_t n = 1; n < hit.occurrences; ++n) {
                hits[size++] = {hit.time - n * period, hit.track, hit.event, 1};
            }
        }
    }
    auto selected = std::span(hits).first(size);
    std::sort(selected.begin(), selected.end(),
              [&](const Hit& a, const Hit& b) {
                  return a.time == b.time ? authorOrder(a, b) : a.time < b.time;
              });
    for (const auto& hit : selected) {
        sounds.push_back(tracks[hit.track].events[hit.event].asset);
    }
}
}  // namespace

Emitter::Emitter(const std::string& resourceKey)
    : impl_(std::make_unique<Impl>()) {
    if (!resourceKey.empty()) {
        load(resourceKey);
    }
}

Emitter::~Emitter() = default;

void Emitter::load(const std::string& resourceKey) {
    setConfiguration(
        ludork::engine::emitters::loadEmitterConfiguration(resourceKey));
}

void Emitter::setConfiguration(const EmitterConfiguration& configuration) {
    EmitterConfiguration saved = configuration;
    for (const AnimationTimeTag& tag : saved.timeTags) {
        if (ludork::standard::unicode::stripWhitespace(tag.tag).empty()) {
            throw std::invalid_argument(
                "Particle time tag name cannot be blank");
        }
        if (!std::isfinite(tag.time) || tag.time < 0.0f) {
            throw std::invalid_argument(
                "Particle time tag must have a finite non-negative time: " +
                tag.tag);
        }
    }
    std::stable_sort(
        saved.timeTags.begin(), saved.timeTags.end(),
        [](const AnimationTimeTag& left, const AnimationTimeTag& right) {
            return left.time < right.time;
        });
    auto compiled =
        ludork::engine::emitters::compileEmitterConfiguration(saved);
    impl_->backend.setConfiguration(std::move(compiled));
    impl_->configuration = std::move(saved);
}

EmitterConfiguration Emitter::getConfiguration() const {
    return impl_->configuration;
}

std::vector<AnimationTimeTag> Emitter::getAllTimeTags() const {
    return impl_->configuration.timeTags;
}

void Emitter::play() {
    impl_->backend.play();
}

void Emitter::pause() {
    impl_->backend.pause();
}

void Emitter::resume() {
    impl_->backend.resume();
}

void Emitter::restart() {
    impl_->backend.restart();
}

void Emitter::stop(bool clear) {
    impl_->backend.stop(clear);
}

void Emitter::emit(const std::string& trackName, int count) {
    impl_->backend.emit(trackName, count);
}

void Emitter::breakTrail(const std::string& trackName) {
    impl_->backend.breakTrail(trackName);
}

void Emitter::setSpeed(float speed) {
    impl_->backend.setSpeed(speed);
}

void Emitter::setColour(const sf::Color& colour) {
    impl_->backend.setColour(colour);
}

void Emitter::setColourParameter(const std::string& name,
                                 const sf::Color& value) {
    impl_->backend.setColourParameter(name, value);
}

void Emitter::resetColourParameter(const std::string& name) {
    impl_->backend.setColourParameter(name, std::nullopt);
}

void Emitter::setFloatParameter(const std::string& name, float value) {
    impl_->backend.setFloatParameter(name, value);
}

void Emitter::resetFloatParameter(const std::string& name) {
    impl_->backend.setFloatParameter(name, std::nullopt);
}

void Emitter::setVector2Parameter(const std::string& name, sf::Vector2f value) {
    impl_->backend.setVector2Parameter(name, value);
}

void Emitter::resetVector2Parameter(const std::string& name) {
    impl_->backend.setVector2Parameter(name, std::nullopt);
}

void Emitter::resetParameters() {
    setParameters({});
}

void Emitter::setParameters(
    const ludork::runtime::graphics::EmitterParameters& parameters) {
    impl_->backend.setParameters(parameters);
}

float Emitter::getSpeed() const {
    return impl_->backend.getSpeed();
}

float Emitter::getTime() const {
    return static_cast<float>(impl_->backend.getTime());
}

bool Emitter::isPlaying() const {
    return impl_->backend.isPlaying();
}

int Emitter::getCapacity() const {
    return impl_->backend.getCapacity();
}

ludork::runtime::graphics::EmitterStatistics Emitter::getStatistics() const {
    return impl_->backend.getStatistics();
}

void Emitter::setProfiling(bool enabled) {
    impl_->backend.setProfiling(enabled);
}

void Emitter::tick(float deltaTime, std::vector<std::string>* sounds,
                   TrailMotion motion) {
    advance(deltaTime, true, sounds, motion);
}

void Emitter::advance(float deltaTime, bool collectRetired,
                      std::vector<std::string>* sounds, TrailMotion motion) {
    auto& backend = impl_->backend;
    const double previous = backend.getTime();
    const double current = backend.tick(deltaTime, collectRetired, motion);
    const auto& tracks = impl_->configuration.soundTracks;
    if (!sounds || tracks.empty() || backend.isDraining() ||
        current <= previous) {
        return;
    }
    collectSounds(tracks, previous, current, *sounds);
}

void Emitter::drawRibbonGuides(sf::RenderTarget& target,
                               const std::optional<std::string>& onlyTrack) {
    impl_->backend.drawRibbonGuides(target, onlyTrack);
}

void Emitter::draw(sf::RenderTarget& target, sf::RenderStates states,
                   const std::optional<std::string>& onlyTrack) {
    impl_->backend.draw(target, states, onlyTrack);
}

bool Emitter::hasDistortion() const {
    return impl_->backend.hasDistortion();
}

void Emitter::drawDistortion(ludork::runtime::graphics::GpuDistortionPass& pass,
                             const sf::View& view, float opacity,
                             const std::optional<std::string>& onlyTrack) {
    impl_->backend.drawDistortion(pass, view, opacity, onlyTrack);
}

void Emitter::setHostTransform(const sf::Transform& transform) {
    impl_->backend.setHostTransform(transform);
}

void Emitter::resetHostMotion() {
    impl_->backend.resetHostMotion();
}

bool Emitter::isWarming() const {
    return impl_->backend.isWarming();
}

void Emitter::shutdown() noexcept {
    impl_->backend.shutdown();
}

void Emitter::collectGarbage() noexcept {
    ludork::runtime::graphics::GpuEmitterBackend::collectGarbage();
}
