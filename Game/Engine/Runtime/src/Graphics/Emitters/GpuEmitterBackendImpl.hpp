#pragma once
#include <Runtime/Graphics/GpuEmitterBackend.hpp>
#include <Runtime/Graphics/GpuEmitterConfiguration.hpp>
#include <Runtime/Graphics/EmitterParameters.hpp>
#include "GpuTrackImpl.hpp"
#include "GpuStatisticsImpl.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ludork::runtime::graphics {

struct GpuEmitterBackend::Impl {
private:
    static constexpr std::size_t MaximumPendingQueries = 16;

public:
    struct Query {
        std::shared_ptr<sf::rhi::Timer> timer;
        bool pending = false;
        bool simulation = false;
        std::int64_t sample = 0;
        std::uint64_t generation = 0;
        double time = 0;
    };
    struct Retirement {
        std::shared_ptr<GpuResourcesImpl> resources;
        std::vector<std::unique_ptr<GpuTrackImpl>> tracks;
        std::unique_ptr<GpuStatisticsImpl> statistics;
        std::array<Query, MaximumPendingQueries> queries;
        Retirement* next = nullptr;
        static std::atomic<Retirement*> head;
        void enqueue() noexcept;
    };
    std::unique_ptr<Retirement> retirement;
    GpuEmitterConfiguration data;
    std::vector<std::pair<int, std::size_t>> drawOrder;
    std::vector<std::size_t> distortionTracks;
    struct Parameter {
        EmitterParameterValue value;
        bool overridden = false;
        std::vector<std::size_t> tracks;
    };
    struct Group {
        std::size_t parent;
        std::vector<std::size_t> children;
        float childLife = 0;
        float deathChildLife = 0;
    };
    std::unordered_map<std::string, Parameter> parameters;
    std::vector<Group> groups;
    struct Ribbon {
        std::size_t index;
        std::optional<sf::Transform> previousHost;
    };
    std::vector<Ribbon> ribbons;
    int ribbonCapacity = 0;
    void stepRibbons(int steps, double step, TrailMotion motion);
    int capacity = 0;
    std::shared_ptr<GpuResourcesImpl> resources;
    std::vector<std::unique_ptr<GpuTrackImpl>> tracks;
    std::unique_ptr<GpuStatisticsImpl> statistics;
    std::optional<GpuStatisticsImpl::Sample> sample;
    sf::Transform host;
    sf::Vector2f previousPosition;
    sf::Vector2f accumulatedMotion;
    bool checkResumedHost = false;
    bool hasPosition = false;
    bool playing = false;
    bool draining = false;
    double drainTime = 0;
    bool reset = true;
    bool profiling = false;
    bool finished = false;
    std::unordered_map<std::string, int> pending;
    float speed = 1;
    sf::Color colour = sf::Color::White;
    double time = 0;
    double remainder = 0;
    std::array<Query, MaximumPendingQueries> queries{};
    std::size_t queryCursor = 0;
    std::size_t pendingQueries = 0;
    double simulationMs = -1;
    double drawMs = -1;
    std::int64_t frame = 0;
    std::uint64_t generation = 0;
    std::int64_t simulationSample = 0;
    std::int64_t drawSample = 0;
    void prepare();
    Parameter& requireParameter(const std::string& name,
                                const EmitterParameterValue& value);
    void applyParameter(const std::string& name, const Parameter& parameter);
    void updateParameter(const std::string& name, Parameter& parameter,
                         const EmitterParameterValue* value);
    template <typename T>
    void setParameter(const std::string& name, const std::optional<T>& value);
    void stepGroup(const Group& group, float previous, float current,
                   float delta, sf::Vector2f motion);
    bool needsDrawTargetActivation() const;
    Query* beginQuery(bool simulation);
    void endQuery(Query* query);
    void pollQueries();
    void sampleStatistics();
};

}  // namespace ludork::runtime::graphics
