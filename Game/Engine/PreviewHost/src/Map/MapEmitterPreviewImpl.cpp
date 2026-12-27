#include "MapEmitterPreviewImpl.hpp"

#include "MapPreviewData.hpp"

#include <Emitters/EmitterResource.hpp>
#include <Runtime/Json.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace ludork::preview_host {
namespace {
using runtime::StructuredArchive;

const RuntimeData& particleAsset(const RuntimeData::Map& particles,
                                 const std::string& key) {
    const RuntimeData* asset = map_preview_data::optional(particles, key);
    if (asset == nullptr || asset->isNil()) {
        throw std::invalid_argument("Map particle resource was not found: " +
                                    key);
    }
    const RuntimeData::Map& data = map_preview_data::map(*asset);
    const std::string error = map_preview_data::text(data, "previewError");
    if (!error.empty()) {
        throw std::invalid_argument(error);
    }
    if (const auto* tracks = map_preview_data::optional(data, "tracks")) {
        for (const RuntimeValueView value :
             StructuredArchive::read<RuntimeArrayView>(*tracks,
                                                       "Map preview array")) {
            const auto track = StructuredArchive::read<RuntimeMapView>(
                value, "Map preview object");
            const auto curves = track.find("curves");
            if (!curves) {
                continue;
            }
            for (const auto& [channel, curve] :
                 StructuredArchive::read<RuntimeMapView>(
                     *curves, "Map preview object")) {
                if (curve.getIf<std::string>() != nullptr) {
                    throw std::invalid_argument(
                        "Map particle curve must be an inline snapshot: " +
                        key + "." + channel);
                }
            }
        }
    }
    return *asset;
}

}  // namespace

void MapEmitterPreviewImpl::update(const RuntimeData::Map& data,
                                   const MapRenderer::Scene& scene) {
    const RuntimeData::Map& particles =
        map_preview_data::map(map_preview_data::required(data, "particles"));
    const RuntimeData::Array& sprites =
        map_preview_data::array(map_preview_data::required(data, "sprites"));
    struct Slot {
        std::vector<Entry>* group;
        std::size_t index;
    };
    decltype(entries_) next;
    decltype(resources_) nextResources;
    std::unordered_map<Entry*, Slot> transfers;
    for (std::size_t index = 0; index < sprites.size(); ++index) {
        const RuntimeData::Map& fields = map_preview_data::map(sprites[index]);
        const RuntimeData* value =
            map_preview_data::optional(fields, "emitters");
        if (value == nullptr || value->isNil()) {
            continue;
        }
        const MapRenderer::Sprite& sprite = scene.sprites.at(index);
        const auto previous = entries_.find(sprite.id);
        for (const RuntimeData& item : map_preview_data::array(*value)) {
            const RuntimeData::Map& component = map_preview_data::map(item);
            std::string name = map_preview_data::text(component, "name");
            const std::string resource =
                map_preview_data::text(component, "resource");
            if (resource.empty()) {
                continue;
            }
            const auto [cached, inserted] = nextResources.try_emplace(resource);
            if (inserted) {
                const RuntimeData& asset = particleAsset(particles, resource);
                std::string signature = stringifyJSON(asset);
                const auto old = resources_.find(resource);
                if (old != resources_.end() &&
                    old->second->signature == signature) {
                    cached->second = old->second;
                } else {
                    cached->second = std::make_shared<const Resource>(Resource{
                        std::move(signature),
                        ludork::engine::emitters::parseEmitterConfiguration(
                            asset)});
                }
            }
            auto& group = next[sprite.id];
            Entry& entry = group.emplace_back();
            entry.name = std::move(name);
            entry.resource = cached->second;
            const Entry* source = nullptr;
            if (previous != entries_.end()) {
                for (Entry& old : previous->second) {
                    if (old.emitter && old.name == entry.name &&
                        old.resource == entry.resource &&
                        transfers
                            .try_emplace(&old, Slot{&group, group.size() - 1})
                            .second) {
                        source = &old;
                        break;
                    }
                }
            }
            if (source) {
                entry.transform = source->transform;
                entry.visible = source->visible;
                entry.drawn = source->drawn;
                entry.initialize = source->initialize;
            } else {
                entry.emitter = std::make_unique<Emitter>();
                entry.emitter->setConfiguration(entry.resource->configuration);
            }
            const sf::Vector2f bounds =
                map_preview_data::vector(component, "bounds");
            if (bounds.x < 0 || bounds.y < 0) {
                throw std::invalid_argument(
                    "Map emitter bounds must be nonnegative");
            }
            const sf::Vector2f anchor =
                map_preview_data::vector(component, "anchor", {0.5f, 0.5f});
            const sf::Vector2f offset =
                map_preview_data::vector(component, "offset");
            sf::Transform transform = sprite.transform;
            transform.translate({bounds.x * anchor.x + offset.x,
                                 bounds.y * anchor.y + offset.y});
            transform.rotate(sf::degrees(
                map_preview_data::number(component, "rotation", 0)));
            transform.scale(
                map_preview_data::vector(component, "scale", {1, 1}));
            entry.moved = entry.transform != transform;
            entry.transform = transform;
            const bool visible =
                map_preview_data::boolean(fields, "visible", true);
            if (entry.visible != visible) {
                entry.drawn = false;
                entry.visible = visible;
            }
            entry.beforeActor =
                map_preview_data::boolean(component, "beforeActor", false);
            entry.colour = {
                255, 255, 255,
                static_cast<std::uint8_t>(
                    std::clamp(sprite.presentationOpacity, 0.0f, 1.0f) *
                    255.0f)};
        }
    }
    // A map rehash keeps each group stable, but appending may move its entries.
    // Every allocation and validation must finish before ownership changes.
    static_assert(noexcept(entries_.swap(next)));
    static_assert(noexcept(resources_.swap(nextResources)));
    for (const auto& [source, slot] : transfers) {
        source->emitter.swap((*slot.group)[slot.index].emitter);
    }
    entries_.swap(next);
    resources_.swap(nextResources);
    for (auto& group : next) {
        for (Entry& entry : group.second) {
            if (entry.emitter) {
                entry.emitter->shutdown();
            }
        }
    }
    Emitter::collectGarbage();
}

void MapEmitterPreviewImpl::advance(float delta, bool resetMotion) {
    Emitter::collectGarbage();
    if (entries_.empty()) {
        return;
    }
    if (!simulationTarget_) {
        simulationTarget_ =
            std::make_unique<sf::RenderTexture>(sf::Vector2u{1, 1});
    }
    if (!simulationTarget_->setActive(true)) {
        throw std::runtime_error(
            "Cannot activate map emitter simulation target");
    }
    for (auto& group : entries_) {
        for (Entry& entry : group.second) {
            entry.emitter->setHostTransform(entry.transform);
            // Paused redraws also request a motion reset. Preserve an unchanged
            // host unless it was hidden or skipped by the previous layer pass.
            if (!entry.drawn || (entry.moved && (resetMotion || delta == 0))) {
                entry.emitter->resetHostMotion();
            }
            entry.drawn = false;
            entry.moved = false;
            if (entry.initialize) {
                entry.emitter->tick(0);
                entry.initialize = false;
            } else if (delta > 0) {
                entry.emitter->tick(delta);
            }
        }
    }
}

MapRenderer::DrawHooks MapEmitterPreviewImpl::drawHooks(
    ludork::runtime::graphics::GpuDistortionPass& distortion) {
    MapRenderer::DrawHooks hooks;
    if (entries_.empty()) {
        return hooks;
    }
    hooks.hasSpriteHooks = [this](std::uint64_t id) {
        return entries_.contains(id);
    };
    if (std::any_of(entries_.begin(), entries_.end(), [](const auto& pair) {
            return std::any_of(pair.second.begin(), pair.second.end(),
                               [](const Entry& entry) {
                                   return entry.emitter->hasDistortion();
                               });
        })) {
        hooks.drawDistortion = [this, &distortion](std::uint64_t id,
                                                   const sf::View& view,
                                                   float opacity) {
            for (const Entry& entry : entries_.at(id)) {
                entry.emitter->drawDistortion(distortion, view, opacity);
            }
        };
    }
    hooks.beforeSprite = [this](std::uint64_t id, sf::RenderTarget& target,
                                const sf::RenderStates& states) {
        draw(id, target, states, true);
    };
    hooks.afterSprite = [this](std::uint64_t id, sf::RenderTarget& target,
                               const sf::RenderStates& states) {
        draw(id, target, states, false);
    };
    return hooks;
}

void MapEmitterPreviewImpl::draw(std::uint64_t id, sf::RenderTarget& target,
                                 const sf::RenderStates& states, bool before) {
    const auto found = entries_.find(id);
    if (found == entries_.end()) {
        return;
    }
    for (Entry& entry : found->second) {
        if (entry.beforeActor != before || !entry.colour.a) {
            continue;
        }
        entry.drawn = true;
        // MapRenderer includes the presentation opacity in the distortion
        // weight, so the extra tint belongs only to this colour draw.
        entry.emitter->setColour(entry.colour);
        entry.emitter->draw(target, states);
        entry.emitter->setColour(sf::Color::White);
    }
}

void MapEmitterPreviewImpl::clear(bool releaseResources) noexcept {
    for (auto& group : entries_) {
        for (Entry& entry : group.second) {
            if (entry.emitter != nullptr) {
                entry.emitter->shutdown();
            }
        }
    }
    entries_.clear();
    resources_.clear();
    Emitter::collectGarbage();
    if (releaseResources) {
        simulationTarget_.reset();
    }
}

}  // namespace ludork::preview_host
