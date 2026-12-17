#include <Runtime/Graphics/GpuEmitterBackend.hpp>
#include "GpuEmitterBackendImpl.hpp"
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterSubEmitter.hpp>
#include <Runtime/Graphics/GpuDistortionPass.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Window/Context.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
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
    decltype(impl_->parameters) parameters;
    decltype(impl_->drawOrder) order;
    decltype(impl_->distortionTracks) distortionTracks;
    decltype(impl_->groups) groups;
    std::unordered_map<std::string, std::size_t> sourceGroups;
    int capacity = 0;
    std::size_t activeCount = 0;
    for (const auto& track : configuration.tracks) {
        const std::size_t index = activeCount;
        const auto bind = [&](const std::string& name,
                              const EmitterParameterValue& defaultValue) {
            if (name.empty()) {
                return;
            }
            auto [it, inserted] = parameters.try_emplace(name);
            auto& parameter = it->second;
            if (inserted) {
                parameter.value = defaultValue;
            } else if (parameter.value.index() != defaultValue.index()) {
                throw std::invalid_argument(
                    "Conflicting particle parameter types: " + name);
            }
            if (track.enabled && (parameter.tracks.empty() ||
                                  parameter.tracks.back() != index)) {
                parameter.tracks.push_back(index);
            }
        };
        bind(track.colourParameter, sf::Color::White);
        bind(track.sizeParameter, 1.f);
        const bool distort = track.distortion && track.distortion->enabled;
        if (distort) {
            bind(track.distortion->strengthParameter, 1.f);
        }
        if (!track.resident && !track.subEmitter) {
            bind(track.emissionParameter, 1.f);
        }
        for (const auto& field : track.forceFields) {
            if (field.type == EmitterForceField::Type::Attraction ||
                field.type == EmitterForceField::Type::Vortex) {
                bind(field.targetParameter, sf::Vector2f{});
            }
        }
        if (!track.enabled) {
            continue;
        }
        const int lanes = track.subEmitter ? track.subEmitter->count : 1;
        if (lanes <= 0 || track.capacity <= 0 ||
            track.capacity >
                (std::numeric_limits<int>::max() - capacity) / lanes) {
            throw std::invalid_argument(
                "Particle capacity exceeds integer limit");
        }
        capacity += track.capacity * lanes;
        ++activeCount;
        if (distort) {
            distortionTracks.push_back(index);
        }
        if (!distort || !track.distortion->distortionOnly) {
            order.emplace_back(track.sortOrder, index);
        }
        if (!track.subEmitter) {
            sourceGroups.emplace(track.name, groups.size());
            groups.push_back({index, {}});
        }
    }
    std::size_t index = 0;
    for (const auto& track : configuration.tracks) {
        if (!track.enabled) {
            continue;
        }
        if (const auto& trigger = track.subEmitter) {
            auto& group = groups.at(sourceGroups.at(trigger->sourceTrack));
            group.children.push_back(index);
            group.childLife = std::max(group.childLife, track.lifetime.y);
            if (trigger->event == EmitterSubEmitter::Event::Death) {
                group.deathChildLife =
                    std::max(group.deathChildLife, track.lifetime.y);
            }
        }
        ++index;
    }
    std::ranges::sort(order);
    shutdown();
    impl_->data = std::move(configuration);
    impl_->parameters = std::move(parameters);
    impl_->drawOrder = std::move(order);
    impl_->distortionTracks = std::move(distortionTracks);
    impl_->groups = std::move(groups);
    impl_->capacity = capacity;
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
    if (!impl_->draining) {
        impl_->drainTime = impl_->time;
    }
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
    if (found == impl_->data.tracks.end() || found->resident ||
        found->subEmitter) {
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
void GpuEmitterBackend::setColourParameter(const std::string& name,
                                           std::optional<sf::Color> value) {
    impl_->setParameter(name, value);
}
void GpuEmitterBackend::setFloatParameter(const std::string& name,
                                          std::optional<float> value) {
    impl_->setParameter(name, value);
}
void GpuEmitterBackend::setVector2Parameter(const std::string& name,
                                            std::optional<sf::Vector2f> value) {
    impl_->setParameter(name, value);
}
void GpuEmitterBackend::setParameters(const EmitterParameters& parameters) {
    for (const auto& [name, value] : parameters) {
        impl_->requireParameter(name, value);
    }
    for (auto& [name, parameter] : impl_->parameters) {
        const auto found = parameters.find(name);
        impl_->updateParameter(
            name, parameter,
            found != parameters.end() ? &found->second : nullptr);
    }
}

GpuEmitterBackend::Impl::Parameter& GpuEmitterBackend::Impl::requireParameter(
    const std::string& name, const EmitterParameterValue& value) {
    const auto found = parameters.find(name);
    if (found == parameters.end()) {
        throw std::invalid_argument("Unknown particle parameter: " + name);
    }
    if (found->second.value.index() != value.index()) {
        throw std::invalid_argument("Incorrect particle parameter type: " +
                                    name);
    }
    if (const auto* scalar = std::get_if<float>(&value);
        scalar && (!std::isfinite(*scalar) || *scalar < 0)) {
        throw std::invalid_argument(
            "Particle multiplier must be finite and nonnegative: " + name);
    }
    if (const auto* point = std::get_if<sf::Vector2f>(&value);
        point && (!std::isfinite(point->x) || !std::isfinite(point->y))) {
        throw std::invalid_argument("Particle target must be finite: " + name);
    }
    return found->second;
}

template <typename T>
void GpuEmitterBackend::Impl::setParameter(const std::string& name,
                                           const std::optional<T>& value) {
    const EmitterParameterValue typed = value.value_or(T{});
    updateParameter(name, requireParameter(name, typed),
                    value ? &typed : nullptr);
}

void GpuEmitterBackend::Impl::updateParameter(
    const std::string& name, Parameter& parameter,
    const EmitterParameterValue* value) {
    if (parameter.overridden == (value != nullptr) &&
        (!value || parameter.value == *value)) {
        return;
    }
    parameter.overridden = value != nullptr;
    if (value) {
        parameter.value = *value;
    }
    if (!tracks.empty()) {
        applyParameter(name, parameter);
    }
}

void GpuEmitterBackend::Impl::applyParameter(const std::string& name,
                                             const Parameter& parameter) {
    for (const auto index : parameter.tracks) {
        auto& track = *tracks[index];
        if (const auto* scalar = std::get_if<float>(&parameter.value)) {
            const float scale = parameter.overridden ? *scalar : 1.f;
            if (track.definition.sizeParameter == name) {
                track.sizeScale = scale;
            }
            const auto& distortion = track.definition.distortion;
            if (distortion && distortion->enabled &&
                distortion->strengthParameter == name) {
                track.distortionScale = scale;
            }
            if (track.definition.emissionParameter == name) {
                track.emissionScale = scale;
            }
        } else if (const auto* tint =
                       std::get_if<sf::Color>(&parameter.value)) {
            track.parameterColour =
                parameter.overridden ? *tint : sf::Color::White;
        } else {
            track.setVector2Parameter(
                name,
                parameter.overridden
                    ? std::optional{std::get<sf::Vector2f>(parameter.value)}
                    : std::nullopt);
        }
    }
}
float GpuEmitterBackend::getTime() const {
    return static_cast<float>(impl_->time);
}
bool GpuEmitterBackend::isPlaying() const {
    return impl_->playing;
}
int GpuEmitterBackend::getCapacity() const {
    return impl_->capacity;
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
        tracks.swap(prepared);
        for (const auto& [name, parameter] : parameters) {
            if (parameter.overridden) {
                applyParameter(name, parameter);
            }
        }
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
        for (const auto& group : track->buffers) {
            buffers.emplace_back(group[track->input],
                                 track->definition.capacity);
        }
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

void GpuEmitterBackend::Impl::stepGroup(const Group& group, float previous,
                                        float current, float delta,
                                        sf::Vector2f motion) {
    auto& parent = *tracks[group.parent];
    parent.step(previous, current, delta, motion.length(), motion, host,
                data.seed, draining);
    const float clock =
        parent.warmEnd > 0 ? current : parent.warmTime + current;
    for (const auto child : group.children) {
        tracks[child]->stepChild(parent, clock, delta, host, data.seed,
                                 draining);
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
        for (const auto& group : impl_->groups) {
            auto& track = impl_->tracks[group.parent];
            if (track->warmTime + PrewarmTimeTolerance < track->warmEnd) {
                const float previous = track->warmTime;
                track->warmTime = std::min(track->warmEnd,
                                           previous + static_cast<float>(step));
                impl_->stepGroup(group, previous, track->warmTime,
                                 track->warmTime - previous, {});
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
        for (const auto& group : impl_->groups) {
            impl_->stepGroup(group, previous, static_cast<float>(impl_->time),
                             static_cast<float>(step), motion);
        }
        impl_->remainder -= step;
    }
    if (steps > 0) {
        impl_->accumulatedMotion = {};
    }
    impl_->endQuery(query);
    bool finished = true;
    for (const auto& group : impl_->groups) {
        const auto& track = *impl_->tracks[group.parent];
        const auto& data = track.definition;
        double lastBirth =
            std::max(track.lastBirth, data.delay + data.duration);
        if (impl_->draining) {
            lastBirth =
                data.resident && data.loop ? impl_->drainTime : track.lastBirth;
        }
        const double deathTail =
            group.deathChildLife > 0 ? group.deathChildLife + step : 0.0;
        const double childStart =
            impl_->draining ? impl_->drainTime : lastBirth;
        const double end = std::max(lastBirth + data.lifetime.y + deathTail,
                                    childStart + group.childLife);
        if ((!impl_->draining && data.loop) || impl_->time < end) {
            finished = false;
            break;
        }
    }
    if (finished) {
        impl_->finished = true;
        impl_->playing = false;
    }
}
void GpuEmitterBackend::draw(sf::RenderTarget& target, sf::RenderStates states,
                             const std::optional<std::string>& onlyTrack) {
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
            const auto& track = impl_->tracks[entry.second];
            if (!onlyTrack || *onlyTrack == track->definition.name) {
                track->draw(target, states, impl_->host, impl_->colour);
            }
        }
    }
    impl_->sampleStatistics();
    impl_->endQuery(query);
}
bool GpuEmitterBackend::hasDistortion() const {
    return !impl_->distortionTracks.empty() && !impl_->reset &&
           !impl_->finished && !impl_->tracks.empty() && impl_->colour.a != 0;
}
void GpuEmitterBackend::drawDistortion(
    GpuDistortionPass& pass, const sf::View& view, float opacity,
    const std::optional<std::string>& onlyTrack) {
    if (!hasDistortion() || opacity <= 0.f) {
        return;
    }
    sf::Color colour = impl_->colour;
    colour.a = static_cast<std::uint8_t>(colour.a * std::min(1.f, opacity));
    if (!colour.a) {
        return;
    }
    sf::RenderTexture* target = nullptr;
    for (const auto index : impl_->distortionTracks) {
        auto& track = *impl_->tracks[index];
        if ((onlyTrack && track.definition.name != *onlyTrack) ||
            !track.hasDistortion()) {
            continue;
        }
        if (!target) {
            target = &pass.target();
            target->setView(view);
        }
        track.drawDistortion(*target, sf::RenderStates::Default, impl_->host,
                             colour);
    }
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
