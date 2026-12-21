#include "AnimationSupport.hpp"
#include "ValueReader.hpp"
#include "AnimationImpl.hpp"

#include <LuaError.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/Graphics/StructuredTypes.hpp>
#include <UI/Canvas.hpp>

#include <algorithm>
#include <cctype>
#include <concepts>
#include <cstdint>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ludork::engine::ui_asset_runtime_impl {
namespace {

using ludork::runtime::value_reader::findValue;
using ludork::runtime::value_reader::requireArray;
using ludork::runtime::value_reader::requireMap;

std::string definitionKey(const std::string& name,
                          const std::optional<std::string>& target) {
    return target.value_or("") + '\x1f' + name;
}

bool isBlank(const std::string& value) {
    return value.empty() ||
           std::all_of(value.begin(), value.end(), [](unsigned char character) {
               return std::isspace(character) != 0;
           });
}

template <typename Key>
void parseTrack(const RuntimeData::Map& tracks, const std::string& name,
                const std::string& source, float duration,
                std::vector<Key>& keys) {
    const auto* track = findValue(tracks, name);
    if (!track) {
        return;
    }
    using Value = decltype(Key::value);
    const std::string path = source + "." + name;
    const RuntimeData::Array& values = requireArray(*track, path);
    if (values.empty()) {
        throw std::invalid_argument(path + " must contain at least one key");
    }
    keys.reserve(values.size());
    float previous = -1.0f;
    for (std::size_t index = 0; index < values.size(); ++index) {
        const std::string keySource =
            runtime::StructuredArchive::elementPath(path, index);
        const auto& fields = requireMap(values[index], keySource);
        requireOnlyKeys(fields, {"time", "value"}, keySource);
        const auto* time = findValue(fields, "time");
        const auto* value = findValue(fields, "value");
        if (!time || !value) {
            throw std::invalid_argument(keySource + " requires time and value");
        }
        Key key;
        key.time =
            runtime::StructuredArchive::read<float>(*time, keySource + ".time");
        const auto validateTime = [&] {
            if (key.time < 0.0f || key.time > duration ||
                key.time <= previous) {
                throw std::invalid_argument(
                    keySource +
                    ".time must be strictly ordered within duration");
            }
        };
        if constexpr (std::same_as<Value, sf::Color>) {
            validateTime();
        }
        if constexpr (std::same_as<Value, sf::Vector2f>) {
            key.value = runtime::StructuredArchive::read<Value>(
                *value, keySource + ".value", VectorSizeError);
        } else {
            key.value = runtime::StructuredArchive::read<Value>(
                *value, keySource + ".value");
        }
        if constexpr (!std::same_as<Value, sf::Color>) {
            validateTime();
        }
        if constexpr (std::same_as<Value, sf::Vector2f>) {
            if (name == "scale" && (key.value.x < 0.0f || key.value.y < 0.0f)) {
                throw std::invalid_argument(keySource +
                                            ".value cannot be negative");
            }
        }
        keys.push_back(key);
        previous = key.time;
    }
}

template <typename Key, typename Value, typename Interpolate>
Value evaluate(const std::vector<Key>& keys, float time, const Value& identity,
               Interpolate interpolate) {
    if (keys.empty()) {
        return identity;
    }
    if (time <= keys.front().time) {
        return keys.front().value;
    }
    if (time >= keys.back().time) {
        return keys.back().value;
    }
    const auto upper = std::upper_bound(keys.begin(), keys.end(), time,
                                        [](float value, const Key& key) {
                                            return value < key.time;
                                        });
    const Key& right = *upper;
    const Key& left = *(upper - 1);
    const float factor = (time - left.time) / (right.time - left.time);
    return interpolate(left.value, right.value, factor);
}

float evaluateScalar(
    const std::vector<AnimationDefinition::AnimationScalarKey>& keys,
    float time, float identity) {
    return evaluate(keys, time, identity,
                    [](float left, float right, float factor) {
                        return left + (right - left) * factor;
                    });
}

sf::Vector2f evaluateVector(
    const std::vector<AnimationDefinition::AnimationVectorKey>& keys,
    float time, const sf::Vector2f& identity) {
    return evaluate(
        keys, time, identity,
        [](const sf::Vector2f& left, const sf::Vector2f& right, float factor) {
            return left + (right - left) * factor;
        });
}

sf::Color evaluateColour(
    const std::vector<AnimationDefinition::AnimationColourKey>& keys,
    float time) {
    return evaluate(
        keys, time, sf::Color::White,
        [](const sf::Color& left, const sf::Color& right, float factor) {
            const auto channel = [factor](std::uint8_t leftValue,
                                          std::uint8_t rightValue) {
                return static_cast<std::uint8_t>(
                    std::clamp(std::lround(static_cast<float>(leftValue) +
                                           (static_cast<float>(rightValue) -
                                            static_cast<float>(leftValue)) *
                                               factor),
                               0L, 255L));
            };
            return sf::Color(channel(left.r, right.r), channel(left.g, right.g),
                             channel(left.b, right.b),
                             channel(left.a, right.a));
        });
}

void applyColour(const std::shared_ptr<ControlBase>& control,
                 const void* source, const sf::Color& colour) {
    if (control == nullptr) {
        return;
    }
    control->setPresentationColour(source, colour);
    if (ludork::Cast<Canvas>(control.get()) != nullptr) {
        return;
    }
    for (const std::shared_ptr<ControlBase>& child : control->getChildren()) {
        applyColour(child, source, colour);
    }
}

void clearColour(const std::shared_ptr<ControlBase>& control,
                 const void* source) {
    if (control == nullptr) {
        return;
    }
    control->clearPresentationColour(source);
    if (ludork::Cast<Canvas>(control.get()) != nullptr) {
        return;
    }
    for (const std::shared_ptr<ControlBase>& child : control->getChildren()) {
        clearColour(child, source);
    }
}

void applyAnimationSample(const std::shared_ptr<ActiveAnimation>& active,
                          float time) {
    const AnimationDefinition& definition = *active->definition;
    active->target->setPresentationTransform(
        evaluateVector(definition.translation, time, {0.0f, 0.0f}),
        evaluateScalar(definition.rotation, time, 0.0f),
        evaluateVector(definition.scale, time, {1.0f, 1.0f}), definition.pivot);
    if (!definition.colour.empty()) {
        applyColour(active->target, active.get(),
                    evaluateColour(definition.colour, time));
    }
}

void clearAnimationPresentation(
    const std::shared_ptr<ActiveAnimation>& active) {
    if (active == nullptr || active->target == nullptr) {
        return;
    }
    active->target->resetPresentationTransform();
    clearColour(active->target, active.get());
    active->onFinished = {};
}

std::shared_ptr<const AnimationDefinition> localDefinition(
    const std::shared_ptr<AssetImpl>& impl, const std::string& name,
    const std::optional<std::string>& target) {
    const auto iterator = impl->animations.find(definitionKey(name, target));
    return iterator == impl->animations.end() ? nullptr : iterator->second;
}

std::optional<ResolvedAnimation> resolve(
    const std::shared_ptr<AssetImpl>& impl, const std::string& name,
    const std::optional<std::string>& target) {
    if (impl == nullptr || name.empty()) {
        return std::nullopt;
    }
    if (target.has_value()) {
        const auto nested = impl->nestedImpls.find(*target);
        if (nested != impl->nestedImpls.end()) {
            return resolve(nested->second, name, std::nullopt);
        }
        const std::shared_ptr<const AnimationDefinition> definition =
            localDefinition(impl, name, target);
        const auto control = impl->controls.find(*target);
        if (definition == nullptr || control == impl->controls.end()) {
            return std::nullopt;
        }
        const std::string activeKey =
            control->second->control == impl->root->control ? "" : *target;
        return ResolvedAnimation{impl, definition, control->second->control,
                                 activeKey};
    }

    if (const std::shared_ptr<AssetImpl> parent = impl->parentImpl.lock()) {
        const std::shared_ptr<const AnimationDefinition> override =
            localDefinition(parent, name, impl->parentNodeName);
        if (override != nullptr) {
            return ResolvedAnimation{impl, override, impl->root->control, ""};
        }
    }
    const std::shared_ptr<const AnimationDefinition> definition =
        localDefinition(impl, name, std::nullopt);
    if (definition == nullptr) {
        return std::nullopt;
    }
    return ResolvedAnimation{impl, definition, impl->root->control, ""};
}

void clearActiveTarget(const ResolvedAnimation& resolved) {
    const auto iterator =
        resolved.owner->activeAnimations.find(resolved.activeKey);
    if (iterator == resolved.owner->activeAnimations.end()) {
        return;
    }
    clearAnimationPresentation(iterator->second);
    resolved.owner->activeAnimations.erase(iterator);
}

void stopResolved(const ResolvedAnimation& resolved) {
    const auto iterator =
        resolved.owner->activeAnimations.find(resolved.activeKey);
    if (iterator == resolved.owner->activeAnimations.end() ||
        iterator->second->definition->name != resolved.definition->name) {
        return;
    }
    clearActiveTarget(resolved);
}

void update(const std::shared_ptr<AssetImpl>& impl, float deltaTime) {
    if (impl == nullptr || deltaTime < 0.0f) {
        return;
    }
    std::vector<PendingCallback> callbacks;
    std::vector<std::pair<std::string, std::shared_ptr<ActiveAnimation>>>
        snapshot;
    snapshot.reserve(impl->activeAnimations.size());
    for (const auto& [key, active] : impl->activeAnimations) {
        snapshot.emplace_back(key, active);
    }
    for (const auto& [activeKey, active] : snapshot) {
        if (active == nullptr || !active->playing) {
            continue;
        }
        active->elapsed =
            std::min(active->definition->duration, active->elapsed + deltaTime);
        applyAnimationSample(active, active->elapsed);
        if (active->elapsed >= active->definition->duration) {
            active->playing = false;
            if (active->onFinished) {
                callbacks.push_back(
                    {activeKey, active, std::move(active->onFinished)});
            }
        }
    }
    for (const PendingCallback& pending : callbacks) {
        const auto iterator = impl->activeAnimations.find(pending.activeKey);
        if (iterator != impl->activeAnimations.end() &&
            iterator->second == pending.active) {
            ludork::standard::dispatchLuaCallback("UI animation onFinished",
                                                  pending.callback);
        }
    }
}

}  // namespace

void parseAnimations(const RuntimeData::Map& asset, AssetImpl& impl,
                     const std::string& source) {
    const auto animationsValue = findValue(asset, "animations");
    if (!animationsValue) {
        return;
    }
    const RuntimeData::Array& animations =
        requireArray(*animationsValue, source + ".animations");
    for (std::size_t index = 0; index < animations.size(); ++index) {
        const std::string animationSource =
            source + ".animations[" + std::to_string(index) + "]";
        const RuntimeData::Map& data =
            requireMap(animations[index], animationSource);
        requireOnlyKeys(data, {"name", "target", "duration", "pivot", "tracks"},
                        animationSource);
        const auto nameValue = findValue(data, "name");
        const auto targetValue = findValue(data, "target");
        const auto durationValue = findValue(data, "duration");
        const auto tracksValue = findValue(data, "tracks");
        if (!nameValue || !targetValue || !durationValue || !tracksValue) {
            throw std::invalid_argument(
                animationSource +
                " requires name, target, duration, and tracks");
        }

        std::shared_ptr<AnimationDefinition> definition =
            std::make_shared<AnimationDefinition>();
        definition->name = runtime::StructuredArchive::read<std::string>(
            *nameValue, animationSource + ".name");
        if (isBlank(definition->name)) {
            throw std::invalid_argument(animationSource +
                                        ".name cannot be empty");
        }
        definition->target =
            runtime::StructuredArchive::read<std::optional<std::string>>(
                *targetValue, animationSource + ".target");
        if (definition->target) {
            if (definition->target->empty() ||
                (!impl.controls.contains(*definition->target) &&
                 !impl.nestedImpls.contains(*definition->target))) {
                throw std::invalid_argument(animationSource +
                                            ".target is not a local UI node");
            }
        }
        definition->duration = runtime::StructuredArchive::read<float>(
            *durationValue, animationSource + ".duration");
        if (definition->duration <= 0.0f) {
            throw std::invalid_argument(animationSource +
                                        ".duration must be positive");
        }
        const runtime::StructuredArchive::Reader fields(data, animationSource);
        if (fields.optional("pivot", definition->pivot, VectorSizeError)) {
            if (definition->pivot.x < 0.0f || definition->pivot.x > 1.0f ||
                definition->pivot.y < 0.0f || definition->pivot.y > 1.0f) {
                throw std::invalid_argument(animationSource +
                                            ".pivot must be between 0 and 1");
            }
        }

        const std::string tracksPath = animationSource + ".tracks";
        const auto& tracks = requireMap(*tracksValue, tracksPath);
        requireOnlyKeys(tracks, {"translation", "rotation", "scale", "colour"},
                        tracksPath);
        parseTrack(tracks, "translation", tracksPath, definition->duration,
                   definition->translation);
        parseTrack(tracks, "rotation", tracksPath, definition->duration,
                   definition->rotation);
        parseTrack(tracks, "scale", tracksPath, definition->duration,
                   definition->scale);
        parseTrack(tracks, "colour", tracksPath, definition->duration,
                   definition->colour);

        const std::string key =
            definitionKey(definition->name, definition->target);
        if (!impl.animations.emplace(key, definition).second) {
            throw std::invalid_argument(
                animationSource + " duplicates an animation name and target");
        }
    }
}

void installAnimationUpdater(const std::shared_ptr<AssetImpl>& impl) {
    if (impl == nullptr || impl->root == nullptr ||
        impl->root->control == nullptr) {
        return;
    }
    const std::weak_ptr<AssetImpl> weakImpl = impl;
    impl->root->control->setPresentationUpdater([weakImpl](float deltaTime) {
        if (const std::shared_ptr<AssetImpl> owner = weakImpl.lock()) {
            update(owner, deltaTime);
        }
    });
    impl->root->control->setPresentationRelease([weakImpl]() {
        if (const std::shared_ptr<AssetImpl> owner = weakImpl.lock()) {
            stopAllAnimations(owner);
        }
    });
}

bool hasAnimation(const std::shared_ptr<AssetImpl>& impl,
                  const std::string& name,
                  const std::optional<std::string>& target) {
    return resolve(impl, name, target).has_value();
}

bool playAnimation(const std::shared_ptr<AssetImpl>& impl,
                   const std::string& name,
                   const std::optional<std::string>& target,
                   std::function<void()> onFinished) {
    const std::optional<ResolvedAnimation> resolved =
        resolve(impl, name, target);
    if (!resolved.has_value()) {
        std::cerr << "WARNING:UI animation \"" << name
                  << "\" was not found in \""
                  << (impl == nullptr ? std::string() : impl->assetKey)
                  << "\" for target \"" << target.value_or("Global")
                  << "\"; skipped\n";
        if (onFinished) {
            onFinished();
        }
        return false;
    }
    clearActiveTarget(*resolved);
    std::shared_ptr<ActiveAnimation> active =
        std::make_shared<ActiveAnimation>();
    active->definition = resolved->definition;
    active->target = resolved->target;
    active->onFinished = std::move(onFinished);
    resolved->owner->activeAnimations.insert_or_assign(resolved->activeKey,
                                                       active);
    applyAnimationSample(active, 0.0f);
    return true;
}

void stopAnimation(const std::shared_ptr<AssetImpl>& impl,
                   const std::string& name,
                   const std::optional<std::string>& target) {
    const std::optional<ResolvedAnimation> resolved =
        resolve(impl, name, target);
    if (resolved.has_value()) {
        stopResolved(*resolved);
        return;
    }
    if (impl == nullptr) {
        return;
    }
    if (target.has_value()) {
        const auto nested = impl->nestedImpls.find(*target);
        if (nested != impl->nestedImpls.end()) {
            stopAnimation(nested->second, name, std::nullopt);
            return;
        }
    }
    const std::string activeKey = target.value_or("");
    const auto iterator = impl->activeAnimations.find(activeKey);
    if (iterator != impl->activeAnimations.end() &&
        iterator->second->definition->name == name) {
        clearAnimationPresentation(iterator->second);
        impl->activeAnimations.erase(iterator);
    }
}

bool sampleAnimation(const std::shared_ptr<AssetImpl>& impl,
                     const std::string& name,
                     const std::optional<std::string>& target, float time) {
    const std::optional<ResolvedAnimation> resolved =
        resolve(impl, name, target);
    if (!resolved.has_value()) {
        return false;
    }
    clearActiveTarget(*resolved);
    std::shared_ptr<ActiveAnimation> active =
        std::make_shared<ActiveAnimation>();
    active->definition = resolved->definition;
    active->target = resolved->target;
    active->elapsed = std::clamp(time, 0.0f, resolved->definition->duration);
    active->playing = false;
    resolved->owner->activeAnimations.insert_or_assign(resolved->activeKey,
                                                       active);
    applyAnimationSample(active, active->elapsed);
    return true;
}

void stopAllAnimations(const std::shared_ptr<AssetImpl>& impl) {
    if (impl == nullptr) {
        return;
    }
    for (const auto& [key, active] : impl->activeAnimations) {
        static_cast<void>(key);
        clearAnimationPresentation(active);
    }
    impl->activeAnimations.clear();
    for (const auto& [name, nested] : impl->nestedImpls) {
        static_cast<void>(name);
        stopAllAnimations(nested);
    }
}

}  // namespace ludork::engine::ui_asset_runtime_impl
