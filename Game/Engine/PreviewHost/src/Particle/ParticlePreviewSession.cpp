#include "Protocol/PreviewMessageNames.hpp"
#include "Particle/ParticlePreviewSessionImpl.hpp"
#include "Map/MapPreviewData.hpp"

#include "Protocol/FrameFiles.hpp"
#include "Protocol/PreviewProtocol.hpp"
#include "Rendering/PixelConversion.hpp"

#include <Emitters/Emitter.hpp>
#include <Emitters/EmitterResource.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/Graphics/EmitterStatistics.hpp>
#include <Runtime/Graphics/EmitterParameters.hpp>
#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Utf8Path.hpp>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/View.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ludork::preview_host {
namespace {
namespace reader = ludork::runtime::value_reader;

void updateParameters(Emitter& emitter, const RuntimeData::Map& request) {
    const auto* input = reader::findValue(request, "parameters");
    if (!input || input->isNil()) {
        return;
    }
    const auto& values =
        reader::requireMap(*input, "Particle request.parameters");
    ludork::runtime::graphics::EmitterParameters parameters;
    for (const auto& [name, value] : values) {
        if (const auto* components = value.getIf<RuntimeData::Array>()) {
            if (components->size() == 2) {
                parameters.emplace(name,
                                   map_preview_data::vector(values, name));
            } else {
                parameters.emplace(name,
                                   map_preview_data::colour(values, name));
            }
        } else {
            parameters.emplace(name, reader::requireFloat(
                                         value, "Particle parameter " + name));
        }
    }
    emitter.setParameters(parameters);
}

const RuntimeData& field(const RuntimeData::Map& request,
                         const std::string& name) {
    return ludork::runtime::value_reader::requireValue(request, name,
                                                       "Particle request");
}

double positiveNumber(const RuntimeData::Map& request, const std::string& name,
                      double defaultValue) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(request, name);
    const double result = value == nullptr
                              ? defaultValue
                              : ludork::runtime::value_reader::requireNumber(
                                    *value, "Particle request." + name);
    if (result <= 0.0 || result > std::numeric_limits<float>::max()) {
        throw std::invalid_argument("Particle request." + name +
                                    " must be positive and within float range");
    }
    return result;
}

double nonnegativeNumber(const RuntimeData::Map& request,
                         const std::string& name) {
    const double result = ludork::runtime::value_reader::requireNumber(
        field(request, name), "Particle request." + name);
    if (result < 0.0 || result > std::numeric_limits<float>::max()) {
        throw std::invalid_argument(
            "Particle request." + name +
            " must be nonnegative and within float range");
    }
    return result;
}

double elapsedMilliseconds(std::chrono::steady_clock::time_point begin,
                           std::chrono::steady_clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - begin).count();
}

RuntimeData statisticsData(
    const ludork::runtime::graphics::EmitterStatistics& statistics) {
    RuntimeData::Map result{
        {"capacity",
         RuntimeData(static_cast<std::int64_t>(statistics.capacity))},
        {"ribbonPointCount",
         RuntimeData(static_cast<std::int64_t>(statistics.ribbonPointCount))},
        {"ribbonCapacity",
         RuntimeData(static_cast<std::int64_t>(statistics.ribbonCapacity))},
        {"time", RuntimeData(statistics.time)}};
    const auto add = [&result](const char* name, const auto& value) {
        if (value.has_value()) {
            result.emplace(name, RuntimeData(*value));
        }
    };
    add("renderer", statistics.renderer);
    add("aliveCount", statistics.aliveCount);
    add("sampledTime", statistics.sampledTime);
    add("gpuSimulationMs", statistics.gpuSimulationMs);
    add("simulationSample", statistics.simulationSample);
    add("gpuDrawMs", statistics.gpuDrawMs);
    add("drawSample", statistics.drawSample);
    return RuntimeData(std::move(result));
}

RuntimeData statusResponse(const std::string& type,
                           const std::string& sessionId,
                           std::int64_t generation) {
    return RuntimeData(object({
        {"type", RuntimeData(type)},
        {"sessionId", RuntimeData(sessionId)},
        {"generation", RuntimeData(generation)},
    }));
}

}  // namespace

ParticlePreviewSession::Impl::Session::Session() = default;

ParticlePreviewSession::Impl::Session::~Session() noexcept {
    if (emitter != nullptr) {
        try {
            activate();
            emitter->shutdown();
            Emitter::collectGarbage();
        } catch (const std::exception& exception) {
            std::cerr << "Particle preview shutdown: " << exception.what()
                      << '\n';
        }
        emitter.reset();
    }
    target.reset();
}

void ParticlePreviewSession::Impl::Session::activate() {
    if (!context.setActive(true) ||
        (target != nullptr && !target->setActive(true))) {
        throw std::runtime_error("Failed to activate particle preview context");
    }
}

void ParticlePreviewSession::Impl::Session::configureTarget(
    const sf::Vector2u& size, float zoom) {
    activate();
    const unsigned int maximumSize = sf::Texture::getMaximumSize();
    if (size.x == 0 || size.y == 0 || size.x > maximumSize ||
        size.y > maximumSize) {
        throw std::invalid_argument(
            "Particle preview size must fit the GPU texture size limit");
    }
    if (target == nullptr || target->getSize() != size) {
        target = std::make_unique<sf::RenderTexture>(size);
    }
    activate();
    sf::View view;
    view.setCenter({0.0f, 0.0f});
    view.setSize(
        {static_cast<float>(size.x) / zoom, static_cast<float>(size.y) / zoom});
    target->setView(view);
}

void ParticlePreviewSession::Impl::Session::drawBackground(
    const RuntimeData::Map& request) {
    const auto path = map_preview_data::text(request, "backgroundTexture");
    if (!previewGrid && path.empty()) {
        backdrop.reset();
        return;
    }
    const auto size = target->getSize();
    if (!backdrop || backdrop->getSize() != size || backgroundPath != path) {
        auto next = std::make_unique<sf::RenderTexture>(size);
        next->clear(sf::Color(44, 51, 63));
        if (path.empty()) {
            constexpr float spacing = 20.f;
            const sf::Vector2f bounds(size);
            sf::RectangleShape line;
            line.setFillColor(sf::Color(111, 130, 151));
            for (float x = std::fmod(bounds.x * .5f, spacing); x < bounds.x;
                 x += spacing) {
                line.setSize({1.f, bounds.y});
                line.setPosition({std::floor(x), 0.f});
                next->draw(line);
            }
            for (float y = std::fmod(bounds.y * .5f, spacing); y < bounds.y;
                 y += spacing) {
                line.setSize({bounds.x, 1.f});
                line.setPosition({0.f, std::floor(y)});
                next->draw(line);
            }
        } else {
            auto stream = ludork::runtime::assetStore().open(path);
            const sf::Texture image(*stream);
            sf::Sprite sprite(image);
            const auto extent = sf::Vector2f(image.getSize());
            const auto bounds = sf::Vector2f(size);
            const float cover =
                std::max(bounds.x / extent.x, bounds.y / extent.y);
            sprite.setScale({cover, cover});
            sprite.setPosition((bounds - extent * cover) * .5f);
            next->draw(sprite);
        }
        next->display();
        backdrop = std::move(next);
        backgroundPath = path;
    }
    const sf::View view = target->getView();
    distortion.begin(size, view.getSize());
    if (previewGrid &&
        map_preview_data::boolean(request, "distortionPreview", true)) {
        emitter->drawDistortion(distortion, view, 1.f, soloTrack);
    }
    sf::RenderStates states(sf::BlendNone);
    states.shader = distortion.finish(backdrop->getTexture());
    target->setView(target->getDefaultView());
    target->draw(sf::Sprite(backdrop->getTexture()), states);
    target->setView(view);
}

void ParticlePreviewSession::Impl::Session::tick(float deltaTime,
                                                 bool playSounds) {
    static constexpr Emitter::TrailMotion demo = [](double time) {
        return sf::Vector2f{static_cast<float>(80 * std::sin(time * 3)),
                            static_cast<float>(32 * std::sin(time * 6))};
    };
    emitter->tick(deltaTime, playSounds ? &sounds : nullptr,
                  trailMotion == "demo" ? demo : nullptr);
}

void ParticlePreviewSession::Impl::Session::rewind() {
    emitter->restart();
    emitter->pause();
    seekTime.reset();
    seekSteps = 0;
    timeOffset = 0;
}

bool ParticlePreviewSession::Impl::Session::seek(double time) {
    const double stepCount =
        std::floor(time * simulationRate + StepRoundingTolerance);
    if (stepCount >=
        static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
        throw std::invalid_argument("Particle seek time is too large");
    }
    if (!seekTime.has_value() || *seekTime != time) {
        rewind();
        seekTime = time;
    }
    const std::int64_t targetSteps = static_cast<std::int64_t>(stepCount);
    const std::chrono::steady_clock::time_point begin =
        std::chrono::steady_clock::now();
    emitter->setSpeed(1.0f);
    emitter->resume();
    for (int count = 0; count < MaximumSeekSteps &&
                        (emitter->isWarming() || seekSteps < targetSteps);
         ++count) {
        if (emitter->isWarming()) {
            emitter->tick(0.0f);
        } else if (!emitter->isPlaying()) {
            seekSteps = targetSteps;
            break;
        } else {
            tick(1.0f / static_cast<float>(simulationRate));
            ++seekSteps;
        }
        if (elapsedMilliseconds(begin, std::chrono::steady_clock::now()) >=
            SeekBudgetMilliseconds) {
            break;
        }
    }
    timeOffset =
        static_cast<double>(seekSteps) / simulationRate - emitter->getTime();
    const bool seeking = emitter->isWarming() || seekSteps < targetSteps;
    emitter->pause();
    return seeking;
}

RuntimeData ParticlePreviewSession::Impl::Session::frame(
    const std::string& sessionId, std::int64_t generation, bool seeking,
    FrameFiles& frameFiles) {
    emitter->draw(*target, sf::RenderStates::Default, soloTrack);
    if (ribbonGuides) {
        emitter->drawRibbonGuides(*target, soloTrack);
    }
    RuntimeData::Array events;
    for (const auto& asset : sounds) {
        events.emplace_back(asset);
    }
    sounds.clear();
    target->display();
    const RuntimeData statistics = statisticsData(emitter->getStatistics());
    const std::chrono::steady_clock::time_point readbackBegin =
        std::chrono::steady_clock::now();
    const sf::Image image = target->getTexture().copyToImage();
    const std::chrono::steady_clock::time_point transferBegin =
        std::chrono::steady_clock::now();
    const sf::Vector2u size = target->getSize();
    const std::vector<std::uint8_t> pixels =
        bgraFromPremultipliedRgba(image, size);
    const std::filesystem::path& framePath = frameFiles.write(pixels);
    const std::chrono::steady_clock::time_point transferEnd =
        std::chrono::steady_clock::now();
    return RuntimeData(object({
        {"type", RuntimeData(FrameResponse)},
        {"sessionId", RuntimeData(sessionId)},
        {"generation", RuntimeData(generation)},
        {"time", RuntimeData(timeOffset + emitter->getTime())},
        {"seeking", RuntimeData(seeking)},
        {"soundEvents", RuntimeData(std::move(events))},
        {"stats", statistics},
        {"previewReadbackMs",
         RuntimeData(elapsedMilliseconds(readbackBegin, transferBegin))},
        {"previewTransferMs",
         RuntimeData(elapsedMilliseconds(transferBegin, transferEnd))},
        {"width", RuntimeData(static_cast<std::int64_t>(size.x))},
        {"height", RuntimeData(static_cast<std::int64_t>(size.y))},
        {"stride", RuntimeData(static_cast<std::int64_t>(size.x) *
                               preview_pixels::BytesPerPixel)},
        {"sharedMemory",
         RuntimeData(object({
             {"filePath", RuntimeData(ludork::standard::pathToUtf8(framePath))},
             {"offset", RuntimeData(std::int64_t{0})},
         }))},
    }));
}

RuntimeData ParticlePreviewSession::Impl::render(
    const RuntimeData::Map& request, FrameFiles& frameFiles) {
    const std::string& sessionId = ludork::runtime::value_reader::requireString(
        field(request, "sessionId"), "Particle request.sessionId");
    const std::int64_t generation =
        ludork::runtime::value_reader::requireInteger(
            field(request, "generation"), "Particle request.generation");
    const std::string& command = ludork::runtime::value_reader::requireString(
        field(request, "command"), "Particle request.command");
    if (sessionId.empty() || generation < 0) {
        throw std::invalid_argument(
            "Particle sessionId must be nonempty and generation nonnegative");
    }
    const auto previousGeneration = generations.find(sessionId);
    const auto iterator = sessions.find(sessionId);
    if (previousGeneration != generations.end() &&
        (generation < previousGeneration->second ||
         (iterator == sessions.end() && command != protocol::command::Close &&
          generation == previousGeneration->second))) {
        return statusResponse(StaleResponse, sessionId, generation);
    }
    if (command == protocol::command::Close) {
        sessions.erase(sessionId);
        generations.insert_or_assign(sessionId, generation);
        return statusResponse(ClosedResponse, sessionId, generation);
    }
    if (command != protocol::command::Load &&
        command != protocol::command::Render && command != AdvanceCommand &&
        command != protocol::command::Seek && command != ResetCommand) {
        throw std::invalid_argument("Unknown particle preview command: " +
                                    command);
    }
    const sf::Vector2u size{
        ludork::runtime::value_reader::requireUnsigned(
            field(request, "width"), "Particle request.width"),
        ludork::runtime::value_reader::requireUnsigned(
            field(request, "height"), "Particle request.height")};
    const float zoom = static_cast<float>(positiveNumber(request, "zoom", 1.0));
    const float speed =
        static_cast<float>(positiveNumber(request, "speed", 1.0));
    if (command == protocol::command::Load) {
        ludork::runtime::value_reader::requireString(
            field(request, "assetKey"), "Particle request.assetKey");
        const RuntimeData& asset = field(request, "asset");
        EmitterConfiguration configuration =
            ludork::engine::emitters::parseEmitterConfiguration(asset);
        std::unique_ptr<Session> loaded = std::make_unique<Session>();
        if (const auto* solo = reader::findValue(request, "soloTrack");
            solo && !solo->isNil()) {
            loaded->soloTrack =
                reader::requireString(*solo, "Particle request.soloTrack");
            const auto selected = std::find_if(
                configuration.tracks.begin(), configuration.tracks.end(),
                [&](const auto& track) {
                    return track.name == *loaded->soloTrack;
                });
            if (selected == configuration.tracks.end()) {
                throw std::invalid_argument("Unknown particle solo track: " +
                                            *loaded->soloTrack);
            }
            for (auto& track : configuration.tracks) {
                if (&track != &*selected &&
                    (!selected->subEmitter ||
                     selected->subEmitter->sourceTrack != track.name)) {
                    track.enabled = false;
                }
            }
        }
        if (const auto* solo = reader::findValue(request, "soloSoundTrack");
            solo && !solo->isNil()) {
            const auto& name =
                reader::requireString(*solo, "Particle request.soloSoundTrack");
            if (loaded->soloTrack ||
                std::none_of(configuration.soundTracks.begin(),
                             configuration.soundTracks.end(),
                             [&name](const auto& track) {
                                 return track.name == name;
                             })) {
                throw std::invalid_argument("Invalid solo sound track: " +
                                            name);
            }
            loaded->soloTrack = name;
            for (auto& track : configuration.soundTracks) {
                track.enabled = track.enabled && track.name == name;
            }
        } else if (loaded->soloTrack) {
            configuration.soundTracks.clear();
        }
        for (const auto& track : configuration.tracks) {
            if (track.enabled && track.ribbon &&
                track.ribbon->type ==
                    ludork::runtime::graphics::EmitterRibbon::Type::Trail) {
                loaded->trails.push_back(track.name);
            }
        }
        using Blend =
            ludork::runtime::graphics::EmitterTrackParameters::BlendMode;
        loaded->previewGrid = std::any_of(
            configuration.tracks.begin(), configuration.tracks.end(),
            [&](const auto& track) {
                return track.enabled &&
                       (!loaded->soloTrack ||
                        track.name == *loaded->soloTrack) &&
                       track.distortion && track.distortion->enabled;
            });
        if (std::any_of(configuration.tracks.begin(),
                        configuration.tracks.end(), [&](const auto& track) {
                            return track.enabled &&
                                   (!loaded->soloTrack ||
                                    track.name == *loaded->soloTrack) &&
                                   (track.blend == Blend::Multiply ||
                                    track.blend == Blend::Screen);
                        })) {
            loaded->background = sf::Color(128, 128, 128);
        }
        loaded->configureTarget(size, zoom);
        loaded->emitter = std::make_unique<Emitter>();
        loaded->emitter->setConfiguration(configuration);
        updateParameters(*loaded->emitter, request);
        loaded->emitter->setProfiling(true);
        loaded->simulationRate = configuration.simulationRate;
        loaded->rewind();
        sessions.insert_or_assign(sessionId, std::move(loaded));
    } else if (iterator == sessions.end()) {
        throw std::invalid_argument("Particle preview session has not loaded");
    }
    Session& session = *sessions.at(sessionId);
    if (command != protocol::command::Load) {
        updateParameters(*session.emitter, request);
    }
    session.configureTarget(size, zoom);
    session.sounds.clear();
    session.ribbonGuides =
        map_preview_data::boolean(request, "ribbonGuides", false);
    const auto motion = map_preview_data::text(request, "trailMotion");
    if (session.trailMotion != motion ||
        map_preview_data::boolean(request, "trailBreak", false)) {
        for (const auto& track : session.trails) {
            session.emitter->breakTrail(track);
        }
        session.trailMotion = motion;
    }
    sf::Transform host;
    if (motion == "mouse" && reader::findValue(request, "trailPosition")) {
        host.translate(map_preview_data::vector(request, "trailPosition"));
    }
    session.emitter->setHostTransform(host);
    session.emitter->setSpeed(speed);
    bool seeking = false;
    if (command == AdvanceCommand) {
        const float deltaTime =
            static_cast<float>(nonnegativeNumber(request, "deltaTime"));
        session.seekTime.reset();
        if (!session.emitter->isPlaying()) {
            session.emitter->resume();
        }
        session.tick(deltaTime,
                     map_preview_data::boolean(request, "playSounds", false));
    } else if (command == protocol::command::Seek) {
        seeking = session.seek(nonnegativeNumber(request, "time"));
    } else if (command == ResetCommand) {
        session.rewind();
    }
    session.target->clear(session.background);
    session.drawBackground(request);
    generations.insert_or_assign(sessionId, generation);
    return session.frame(sessionId, generation, seeking, frameFiles);
}

ParticlePreviewSession::ParticlePreviewSession()
    : impl_(std::make_unique<Impl>()) {}

ParticlePreviewSession::~ParticlePreviewSession() = default;

void ParticlePreviewSession::reset() noexcept {
    impl_->sessions.clear();
    impl_->generations.clear();
}

RuntimeData ParticlePreviewSession::render(const RuntimeData::Map& request,
                                           FrameFiles& frameFiles) {
    return impl_->render(request, frameFiles);
}

}  // namespace ludork::preview_host
