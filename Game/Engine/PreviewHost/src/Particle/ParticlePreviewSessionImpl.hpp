#pragma once

#include "Particle/ParticlePreviewSession.hpp"

#include <Runtime/Graphics/GpuDistortionPass.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Window/Context.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>

class Emitter;

namespace ludork::preview_host {

struct ParticlePreviewSession::Impl {
    struct Session {
        Session();
        ~Session() noexcept;

        void activate();
        void configureTarget(const sf::Vector2u& size, float zoom);
        void drawBackground(const RuntimeData::Map& request);
        void rewind();
        bool seek(double time);
        RuntimeData frame(const std::string& sessionId, std::int64_t generation,
                          bool seeking, FrameFiles& frameFiles);

        sf::Context context;
        std::unique_ptr<sf::RenderTexture> target;
        sf::Color background = sf::Color::Transparent;
        bool previewGrid = false;
        std::string backgroundPath;
        std::unique_ptr<sf::RenderTexture> backdrop;
        ludork::runtime::graphics::GpuDistortionPass distortion;
        std::optional<std::string> soloTrack;
        bool ribbonGuides = false;
        std::string trailMotion;
        std::vector<std::string> trails;
        std::vector<std::string> sounds;
        void tick(float deltaTime, bool playSounds = false);
        std::unique_ptr<Emitter> emitter;
        int simulationRate = 60;
        std::optional<double> seekTime;
        std::int64_t seekSteps = 0;
        double timeOffset = 0;

    private:
        static constexpr char FrameResponse[] = "particleFrame";
        static constexpr int MaximumSeekSteps = 120;
        static constexpr double SeekBudgetMilliseconds = 12.0;
        static constexpr double StepRoundingTolerance = 0.000001;
    };

    RuntimeData render(const RuntimeData::Map& request, FrameFiles& frameFiles);

    std::unordered_map<std::string, std::unique_ptr<Session>> sessions;
    std::unordered_map<std::string, std::int64_t> generations;

private:
    static constexpr char ResetCommand[] = "reset";
    static constexpr char AdvanceCommand[] = "advance";
    static constexpr char ClosedResponse[] = "particleClosed";
    static constexpr char StaleResponse[] = "particleStale";
};

}  // namespace ludork::preview_host
