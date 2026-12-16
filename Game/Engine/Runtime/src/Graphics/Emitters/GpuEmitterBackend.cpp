#include <Runtime/Graphics/GpuEmitterBackend.hpp>
#include "GpuEmitterBackendImpl.hpp"
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Context.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace ludork::runtime::graphics {
std::atomic<GpuEmitterBackend::Impl::Retirement*>
    GpuEmitterBackend::Impl::Retirement::head{nullptr};

void GpuEmitterBackend::Impl::Retirement::enqueue() noexcept {
    next = head.load(std::memory_order_relaxed);
    while (!head.compare_exchange_weak(next, this, std::memory_order_release,
                                       std::memory_order_relaxed)) {}
}

GpuEmitterBackend::GpuEmitterBackend() : impl_(std::make_unique<Impl>()) {}
GpuEmitterBackend::~GpuEmitterBackend() {
    shutdown();
}
void GpuEmitterBackend::setConfiguration(
    GpuEmitterConfiguration configuration) {
    shutdown();
    impl_->data = std::move(configuration);
    impl_->drawOrder.clear();
    impl_->vectorParameters.clear();
    for (const auto& track : impl_->data.tracks) {
        if (track.enabled) {
            impl_->drawOrder.emplace_back(track.sortOrder,
                                          impl_->drawOrder.size());
        }
        for (const auto& field : track.forceFields) {
            if ((field.type == EmitterForceField::Type::Attraction ||
                 field.type == EmitterForceField::Type::Vortex) &&
                !field.targetParameter.empty()) {
                impl_->vectorParameters.try_emplace(field.targetParameter);
            }
        }
    }
    std::ranges::sort(impl_->drawOrder);
    restart();
}
void GpuEmitterBackend::play() {
    if (impl_->draining || !impl_->playing) {
        restart();
    }
}
void GpuEmitterBackend::pause() {
    impl_->playing = false;
    impl_->remainder = 0;
    impl_->accumulatedMotion = {};
}
void GpuEmitterBackend::resume() {
    impl_->playing = true;
    impl_->hasPosition = false;
}
void GpuEmitterBackend::restart() {
    ++impl_->generation;
    impl_->finished = false;
    impl_->pending.clear();
    impl_->sample.reset();
    impl_->simulationMs = -1;
    impl_->drawMs = -1;
    impl_->time = 0;
    impl_->remainder = 0;
    impl_->reset = true;
    impl_->playing = true;
    impl_->draining = false;
    impl_->hasPosition = false;
    impl_->accumulatedMotion = {};
}
void GpuEmitterBackend::stop(bool clear) {
    impl_->draining = true;
    impl_->pending.clear();
    if (clear) {
        ++impl_->generation;
        impl_->simulationMs = -1;
        impl_->drawMs = -1;
        impl_->finished = true;
        impl_->sample.reset();
        impl_->playing = false;
        impl_->reset = true;
        impl_->time = 0;
        impl_->remainder = 0;
    }
}
void GpuEmitterBackend::emit(const std::string& trackName, int count) {
    if (count < 0) {
        throw std::invalid_argument(
            "Particle emission count cannot be negative");
    }
    const auto found =
        std::find_if(impl_->data.tracks.begin(), impl_->data.tracks.end(),
                     [&](const auto& track) {
                         return track.name == trackName;
                     });
    if (found == impl_->data.tracks.end() || found->resident) {
        throw std::invalid_argument("Unknown emission track: " + trackName);
    }
    int& pending = impl_->pending[trackName];
    pending =
        static_cast<int>(std::min(static_cast<std::int64_t>(found->capacity),
                                  static_cast<std::int64_t>(pending) + count));
    impl_->finished = false;
    impl_->playing = true;
}
void GpuEmitterBackend::setSpeed(float speed) {
    if (!std::isfinite(speed) || speed < 0 || speed > MaximumPlaybackSpeed) {
        throw std::invalid_argument("Emitter speed must be in [0,100]");
    }
    impl_->speed = speed;
}
float GpuEmitterBackend::getSpeed() const {
    return impl_->speed;
}
void GpuEmitterBackend::setColour(const sf::Color& colour) {
    impl_->colour = colour;
}
void GpuEmitterBackend::setVector2Parameter(const std::string& name,
                                            sf::Vector2f value) {
    if (!std::isfinite(value.x) || !std::isfinite(value.y)) {
        throw std::invalid_argument(
            "Particle vector parameter must be finite: " + name);
    }
    impl_->setVector2Parameter(name, value);
}
void GpuEmitterBackend::resetVector2Parameter(const std::string& name) {
    impl_->setVector2Parameter(name, std::nullopt);
}
void GpuEmitterBackend::Impl::setVector2Parameter(
    const std::string& name, std::optional<sf::Vector2f> value) {
    const auto found = vectorParameters.find(name);
    if (found == vectorParameters.end()) {
        throw std::invalid_argument("Unknown particle vector parameter: " +
                                    name);
    }
    if (found->second == value) {
        return;
    }
    found->second = value;
    for (auto& track : tracks) {
        track->setVector2Parameter(name, value);
    }
}
float GpuEmitterBackend::getTime() const {
    return static_cast<float>(impl_->time);
}
bool GpuEmitterBackend::isPlaying() const {
    return impl_->playing;
}
int GpuEmitterBackend::getCapacity() const {
    int capacity = 0;
    for (const auto& track : impl_->data.tracks) {
        if (track.enabled) {
            capacity += track.capacity;
        }
    }
    return capacity;
}
void GpuEmitterBackend::setProfiling(bool enabled) {
    impl_->profiling = enabled;
}
void GpuEmitterBackend::setHostTransform(const sf::Transform& transform) {
    impl_->host = transform;
}
void GpuEmitterBackend::resetHostMotion() {
    impl_->hasPosition = false;
    impl_->accumulatedMotion = {};
}
bool GpuEmitterBackend::isWarming() const {
    if (impl_->reset || impl_->tracks.empty()) {
        return std::any_of(impl_->data.tracks.begin(), impl_->data.tracks.end(),
                           [](const auto& track) {
                               return track.enabled && track.prewarm &&
                                      track.loop;
                           });
    }
    return std::any_of(impl_->tracks.begin(), impl_->tracks.end(),
                       [](const auto& track) {
                           return track->warmEnd > 0;
                       });
}
EmitterStatistics GpuEmitterBackend::getStatistics() const {
    EmitterStatistics result;
    result.capacity = getCapacity();
    result.time = impl_->time;
    if (impl_->resources) {
        result.renderer = impl_->resources->renderer;
    }
    if (impl_->sample) {
        result.aliveCount =
            static_cast<std::int64_t>(impl_->sample->aliveCount);
        result.sampledTime = impl_->sample->sampleTime;
    }
    if (impl_->simulationMs >= 0) {
        result.gpuSimulationMs = impl_->simulationMs;
        result.simulationSample = impl_->simulationSample;
    }
    if (impl_->drawMs >= 0) {
        result.gpuDrawMs = impl_->drawMs;
        result.drawSample = impl_->drawSample;
    }
    return result;
}
void GpuEmitterBackend::Impl::prepare() {
    if (!resources) {
        retirement = std::make_unique<Retirement>();
        resources = ludork::runtime::graphics::GpuResourcesImpl::acquire();
    }
    if (tracks.empty()) {
        decltype(tracks) prepared;
        prepared.reserve(data.tracks.size());
        for (const auto& definition : data.tracks) {
            if (definition.enabled) {
                prepared.push_back(
                    std::make_unique<ludork::runtime::graphics::GpuTrackImpl>(
                        definition, resources));
            }
        }
        for (const auto& [name, value] : vectorParameters) {
            if (value) {
                for (auto& track : prepared) {
                    track->setVector2Parameter(name, value);
                }
            }
        }
        tracks.swap(prepared);
    }
    if (reset) {
        statistics.reset();
        sample.reset();
        for (auto& track : tracks) {
            track->reset();
            if (draining) {
                track->warmEnd = 0;
            }
        }
        reset = false;
    }
    for (auto& track : tracks) {
        const auto found = pending.find(track->definition.name);
        if (found != pending.end()) {
            track->pending = static_cast<int>(std::min(
                static_cast<std::int64_t>(track->definition.capacity),
                static_cast<std::int64_t>(track->pending) + found->second));
        }
    }
    pending.clear();
}
bool GpuEmitterBackend::Impl::needsDrawTargetActivation() const {
    if (!resources || tracks.empty() || reset || profiling || pendingQueries) {
        return true;
    }
    const sf::GraphicsBackend backend = resources->device->backend();
    return (backend == sf::GraphicsBackend::OpenGL ||
            backend == sf::GraphicsBackend::OpenGLES) &&
           sf::Context::getActiveContextId() == 0;
}
void GpuEmitterBackend::Impl::sampleStatistics() {
    if (!profiling) {
        return;
    }
    if (!statistics) {
        statistics =
            std::make_unique<ludork::runtime::graphics::GpuStatisticsImpl>(
                resources);
    }
    if (const auto value = statistics->poll()) {
        sample = value;
    }
    std::vector<GpuStatisticsImpl::StateBuffer> buffers;
    buffers.reserve(tracks.size());
    for (const auto& track : tracks) {
        buffers.emplace_back(track->buffers[track->input],
                             track->definition.capacity);
    }
    statistics->submit(buffers, time,
                       finished && (!sample || sample->sampleTime < time));
}
GpuEmitterBackend::Impl::Query* GpuEmitterBackend::Impl::beginQuery(
    bool simulation) {
    pollQueries();
    if (!profiling || !resources->device->capabilities().timers) {
        return nullptr;
    }
    Query& query = queries[queryCursor];
    if (query.pending) {
        return nullptr;
    }
    query.timer = resources->device->beginTimer();
    if (!query.timer) {
        return nullptr;
    }
    query.simulation = simulation;
    query.sample = frame;
    query.generation = generation;
    query.time = time;
    return &query;
}

void GpuEmitterBackend::Impl::endQuery(Query* query) {
    if (query == nullptr) {
        return;
    }
    query->timer->end();
    query->pending = true;
    ++pendingQueries;
    queryCursor = (queryCursor + 1) % queries.size();
}

void GpuEmitterBackend::Impl::pollQueries() {
    if (pendingQueries == 0) {
        return;
    }
    for (Query& query : queries) {
        if (!query.pending) {
            continue;
        }
        const auto milliseconds = query.timer->elapsedMilliseconds();
        if (!milliseconds) {
            continue;
        }
        if (query.generation == generation &&
            query.sample >=
                (query.simulation ? simulationSample : drawSample)) {
            (query.simulation ? simulationMs : drawMs) =
                std::isfinite(*milliseconds) && *milliseconds >= 0
                    ? *milliseconds
                    : -1;
            (query.simulation ? simulationSample : drawSample) = query.sample;
        }
        query.pending = false;
        query.timer.reset();
        --pendingQueries;
    }
}

void GpuEmitterBackend::tick(float deltaTime) {
    tick(deltaTime, true);
}

void GpuEmitterBackend::tick(float deltaTime, bool collectRetired) {
    if (!std::isfinite(deltaTime) || deltaTime < 0) {
        throw std::invalid_argument("Invalid Emitter delta time");
    }
    if (collectRetired) {
        collectGarbage();
    }
    if (!impl_->playing || impl_->data.tracks.empty()) {
        return;
    }
    impl_->prepare();
    ++impl_->frame;
    Impl::Query* query = impl_->beginQuery(true);
    const double step = 1.0 / impl_->data.simulationRate;
    bool warming = false;
    for (int iteration = 0; iteration < MaximumPrewarmStepsPerFrame;
         ++iteration) {
        warming = false;
        for (auto& track : impl_->tracks) {
            if (track->warmTime + PrewarmTimeTolerance < track->warmEnd) {
                const float previous = track->warmTime;
                track->warmTime = std::min(track->warmEnd,
                                           previous + static_cast<float>(step));
                track->step(previous, track->warmTime,
                            track->warmTime - previous, 0, {}, impl_->host,
                            impl_->data.seed, false);
                if (track->warmTime + PrewarmTimeTolerance >= track->warmEnd) {
                    track->lastBirth -= track->warmEnd;
                    track->warmEnd = 0;
                }
                warming = true;
            }
        }
        if (!warming) {
            break;
        }
    }
    if (warming) {
        impl_->endQuery(query);
        return;
    }
    const sf::Vector2f position = impl_->host.transformPoint({0, 0});
    if (impl_->hasPosition) {
        impl_->accumulatedMotion += position - impl_->previousPosition;
    }
    impl_->previousPosition = position;
    impl_->hasPosition = true;
    impl_->remainder += static_cast<double>(deltaTime) * impl_->speed;
    const int steps = static_cast<int>(std::min(
        static_cast<double>(MaximumSimulationStepsPerFrame),
        std::floor((impl_->remainder + SimulationStepTolerance) / step)));
    const sf::Vector2f motion =
        steps > 0 ? impl_->accumulatedMotion / static_cast<float>(steps)
                  : sf::Vector2f{};
    for (int index = 0; index < steps; ++index) {
        const float previous = static_cast<float>(impl_->time);
        impl_->time += step;
        for (auto& track : impl_->tracks) {
            track->step(previous, static_cast<float>(impl_->time),
                        static_cast<float>(step), motion.length(), motion,
                        impl_->host, impl_->data.seed, impl_->draining);
        }
        impl_->remainder -= step;
    }
    if (steps > 0) {
        impl_->accumulatedMotion = {};
    }
    impl_->endQuery(query);
    bool finished = true;
    for (const auto& track : impl_->tracks) {
        const auto& data = track->definition;
        const float end =
            impl_->draining
                ? track->lastBirth
                : std::max(track->lastBirth, data.delay + data.duration);
        if ((!impl_->draining && data.loop) ||
            impl_->time < end + data.lifetime.y) {
            finished = false;
            break;
        }
    }
    if (finished) {
        impl_->finished = true;
        impl_->playing = false;
    }
}
void GpuEmitterBackend::draw(sf::RenderTarget& target,
                             sf::RenderStates states) {
    if (impl_->data.tracks.empty()) {
        return;
    }
    const bool invisible = impl_->finished || (!impl_->playing && impl_->reset);
    if (invisible && (!impl_->profiling || !impl_->resources)) {
        return;
    }
    if (impl_->needsDrawTargetActivation() && !target.setActive(true)) {
        throw std::runtime_error("Cannot activate Emitter render target");
    }
    impl_->prepare();
    Impl::Query* query = impl_->beginQuery(false);
    if (!invisible) {
        for (const auto& entry : impl_->drawOrder) {
            impl_->tracks[entry.second]->draw(target, states, impl_->host,
                                              impl_->colour);
        }
    }
    impl_->sampleStatistics();
    impl_->endQuery(query);
}
void GpuEmitterBackend::shutdown() noexcept {
    if (!impl_ || !impl_->resources) {
        return;
    }
    auto retired = std::move(impl_->retirement);
    retired->resources = std::move(impl_->resources);
    retired->tracks = std::move(impl_->tracks);
    retired->statistics = std::move(impl_->statistics);
    retired->queries = std::exchange(impl_->queries, {});
    impl_->pendingQueries = 0;
    impl_->sample.reset();
    impl_->reset = true;
    impl_->playing = false;
    retired.release()->enqueue();
}

bool GpuEmitterBackend::hasPendingGarbage() noexcept {
    return Impl::Retirement::head.load(std::memory_order_acquire) != nullptr;
}

void GpuEmitterBackend::collectGarbage() noexcept {
    if (!hasPendingGarbage()) {
        return;
    }
    auto* entry =
        Impl::Retirement::head.exchange(nullptr, std::memory_order_acquire);
    while (entry != nullptr) {
        std::unique_ptr<Impl::Retirement> retired(entry);
        entry = retired->next;
        const auto backend = retired->resources->device->backend();
        if ((backend == sf::GraphicsBackend::OpenGL ||
             backend == sf::GraphicsBackend::OpenGLES) &&
            sf::Context::getActiveContextId() == 0) {
            retired.release()->enqueue();
        }
    }
}
}  // namespace ludork::runtime::graphics
