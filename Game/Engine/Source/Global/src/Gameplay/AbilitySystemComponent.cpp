#include <Gameplay/AbilitySystemComponent.hpp>
#include "AbilitySystemComponentImpl.hpp"
#include "GameplayValueUtils.hpp"
#include "AbilitySystemComponent/AbilityImpl.hpp"
#include "AbilitySystemComponent/AttributeImpl.hpp"
#include "AbilitySystemComponent/EffectImpl.hpp"
#include <Gameplay/GameplayAbility.hpp>
#include <Gameplay/GameplayAbilityResult.hpp>
#include <Gameplay/GameplayEventData.hpp>
#include <Gameplay/ActiveGameplayEffect.hpp>
#include <Gameplay/GameplayEffectSpec.hpp>
#include <Runtime/RuntimeObject.hpp>
#include <Runtime/RuntimeReference.hpp>

#include <stdexcept>
#include <utility>

AbilitySystemComponent::Impl::Impl(AbilitySystemComponent* ownerComponent,
                                   RuntimeValue systemOwner,
                                   std::shared_ptr<AttributeSet> attributes)
    : component(ownerComponent) {
    state.owner = std::move(systemOwner);
    state.constrain = [this](const std::string& name, GameplayNumber value,
                             const GameplayNumbers& resolvedValues)
        -> std::optional<GameplayNumber> {
        const auto constraint = constraints.find(name);
        if (constraint == constraints.end()) {
            return std::nullopt;
        }
        return constraint->second(std::move(value), self(), resolvedValues);
    };
    ludork::global::ability_system_impl::initialize(state,
                                                    std::move(attributes));
}

std::shared_ptr<AbilitySystemComponent> AbilitySystemComponent::Impl::self()
    const {
    std::shared_ptr<RuntimeObject> ownerObject =
        component->weak_from_this().lock();
    if (ownerObject == nullptr) {
        throw std::logic_error("Ability System has no stable runtime owner");
    }
    return std::shared_ptr<AbilitySystemComponent>(std::move(ownerObject),
                                                   component);
}

AbilitySystemComponent::AbilitySystemComponent(
    RuntimeValue owner, std::shared_ptr<AttributeSet> attributeSet)
    : impl_(std::make_unique<Impl>(this, std::move(owner),
                                   std::move(attributeSet))) {}

AbilitySystemComponent::~AbilitySystemComponent() {
    // Each grant uses the active effect itself as its source. Retire the
    // grants silently when their owning system goes away.
    for (const auto& entry : impl_->state.activeEffects) {
        entry.second->grantedAbilitySpecs.clear();
    }
}

RuntimeValue AbilitySystemComponent::getOwner() const {
    return impl_->state.owner;
}

namespace reference = ludork::runtime::reference;
using ludork::global::gameplay_detail::linkLifetime;

namespace ludork::global::ability_system_impl {

void AbilitySystemImpl::bindParams(RuntimeValue::Array& params) const {
    if (boundComponent.expired()) {
        return;
    }
    for (auto& argument : params) {
        if (argument.getIf<RuntimeHandle>() &&
            reference::rawEqual(argument, owner)) {
            argument = owner;
        }
    }
}

void AbilitySystemImpl::bindGrant(
    const std::shared_ptr<GameplayAbilitySpec>& grant) const {
    if (const auto component = boundComponent.lock()) {
        linkLifetime(RuntimeValue(component), RuntimeValue(grant),
                     RuntimeValue(true));
        grant->bindOwnerLifetime();
    }
}

void AbilitySystemImpl::bindEffect(
    const std::shared_ptr<ActiveGameplayEffect>& active) const {
    if (const auto component = boundComponent.lock()) {
        linkLifetime(RuntimeValue(component), RuntimeValue(active),
                     RuntimeValue(true));
        active->bindOwnerLifetime();
    }
}

void AbilitySystemImpl::releaseBinding(
    const std::shared_ptr<RuntimeObject>& value) const {
    if (const auto component = boundComponent.lock()) {
        linkLifetime(RuntimeValue(component), RuntimeValue(value), {});
    }
}
}  // namespace ludork::global::ability_system_impl

void AbilitySystemComponent::bindOwnerLifetime() {
    auto& state = impl_->state;
    if (state.owner.getIf<RuntimeHandle>() != nullptr) {
        const auto owner = reference::object(state.owner);
        if (!owner) {
            throw std::invalid_argument(
                "Ability System requires a native owner");
        }
        RuntimeValue nativeOwner(
            ludork::runtime::detail::canonicalRuntimeOwner(owner));
        const auto self = impl_->self();
        ludork::global::gameplay_detail::registerAbilityOwner(state.owner);
        linkLifetime(RuntimeValue(self), RuntimeValue("owner"), state.owner);
        state.boundComponent = self;
        state.owner = std::move(nativeOwner);
    }
    for (auto& entry : state.listeners) {
        for (auto& listener : entry.second) {
            state.bindParams(listener.params);
        }
    }
    for (const auto& grant : state.abilities) {
        state.bindGrant(grant);
    }
    for (const auto& entry : state.activeEffects) {
        state.bindEffect(entry.second);
    }
}

std::shared_ptr<AttributeSet> AbilitySystemComponent::getAttributeSet() const {
    return ludork::global::ability_system_impl::getAttributeSet(impl_->state);
}

GameplayNumber AbilitySystemComponent::getNumericAttribute(
    const std::string& name) const {
    return ludork::global::ability_system_impl::getNumericAttribute(
        impl_->state, name);
}

GameplayNumber AbilitySystemComponent::getNumericAttributeBase(
    const std::string& name) const {
    return ludork::global::ability_system_impl::getNumericAttributeBase(
        impl_->state, name);
}

void AbilitySystemComponent::setNumericAttributeBase(
    const std::string& name, const GameplayNumber& value) {
    ludork::global::ability_system_impl::setNumericAttributeBase(impl_->state,
                                                                 name, value);
}

void AbilitySystemComponent::setNumericAttributeBases(
    const GameplayNumbers& values) {
    ludork::global::ability_system_impl::setNumericAttributeBases(impl_->state,
                                                                  values);
}

GameplayNumbers AbilitySystemComponent::getNumericAttributeBases() const {
    return ludork::global::ability_system_impl::getNumericAttributeBases(
        impl_->state);
}

void AbilitySystemComponent::addAttributeChangeListener(
    const std::string& name, RuntimeIdentityPtr callback,
    RuntimeValue::Array params) {
    ludork::global::ability_system_impl::addAttributeChangeListener(
        impl_->state, name, std::move(callback), std::move(params));
}

void AbilitySystemComponent::setNumericAttributeConstraint(
    const std::string& name, NumericConstraint callback) {
    ludork::global::ability_system_impl::requireNumericAttribute(impl_->state,
                                                                 name);
    if (!callback) {
        impl_->constraints.erase(name);
    } else {
        impl_->constraints[name] = std::move(callback);
    }
    ludork::global::ability_system_impl::refreshConstraints(impl_->state);
}

std::shared_ptr<GameplayAbilitySpec> AbilitySystemComponent::giveAbility(
    std::shared_ptr<GameplayAbility> ability, RuntimeValue sourceKey) {
    auto spec = ludork::global::ability_system_impl::giveAbility(
        impl_->state, std::move(ability), std::move(sourceKey));
    ludork::global::ability_system_impl::notifyRevisionChanged(impl_->state);
    return spec;
}

void AbilitySystemComponent::removeAbilitiesBySource(
    const RuntimeValue& sourceKey) {
    const int previousRevision = impl_->state.revision;
    ludork::global::ability_system_impl::removeAbilitiesBySource(impl_->state,
                                                                 sourceKey);
    if (impl_->state.revision != previousRevision) {
        ludork::global::ability_system_impl::notifyRevisionChanged(
            impl_->state);
    }
}

std::shared_ptr<GameplayAbilityResult>
AbilitySystemComponent::tryActivateAbility(
    const std::string& abilityID,
    std::shared_ptr<GameplayEventData> eventData) {
    if (eventData == nullptr) {
        eventData = std::make_shared<GameplayEventData>();
    }
    const std::vector<std::shared_ptr<GameplayAbilitySpec>> matches =
        ludork::global::ability_system_impl::abilityCandidates(impl_->state,
                                                               abilityID);
    if (matches.empty()) {
        return GameplayAbilityResult::Failure(
            std::string(GameplayAbilityResult::CODE_ABILITY_NOT_FOUND),
            ludork::global::ability_system_impl::runtimeMap(
                {{"abilityID", RuntimeValue(abilityID)}}));
    }
    const std::shared_ptr<AbilitySystemComponent> self = impl_->self();
    for (const std::shared_ptr<GameplayAbilitySpec>& spec : matches) {
        const std::shared_ptr<GameplayAbilityResult> gate =
            spec->ability->canActivate(self, eventData);
        if (gate == nullptr) {
            throw std::invalid_argument(
                "Gameplay Ability gate must return GameplayAbilityResult");
        }
        if (gate->ok) {
            const std::shared_ptr<GameplayAbilityResult> result =
                spec->ability->activate(self, eventData);
            if (result == nullptr) {
                throw std::invalid_argument(
                    "Gameplay Ability must return GameplayAbilityResult");
            }
            return result;
        }
    }
    return GameplayAbilityResult::Failure(
        std::string(GameplayAbilityResult::CODE_ABILITY_NOT_ACTIVATED),
        ludork::global::ability_system_impl::runtimeMap(
            {{"abilityID", RuntimeValue(abilityID)}}));
}

std::vector<std::shared_ptr<GameplayAbilitySpec>>
AbilitySystemComponent::getGameplayEventAbilities(
    const std::string& eventTag) const {
    if (eventTag.empty()) {
        throw std::invalid_argument("Gameplay Event Tag must not be empty");
    }
    return ludork::global::ability_system_impl::eventCandidates(impl_->state,
                                                                eventTag);
}

std::vector<std::shared_ptr<GameplayAbilityResult>>
AbilitySystemComponent::handleGameplayEvent(
    const std::shared_ptr<GameplayEventData>& eventData) {
    if (eventData == nullptr) {
        throw std::invalid_argument("Gameplay Event must be GameplayEventData");
    }
    const std::vector<std::shared_ptr<GameplayAbilitySpec>> matches =
        getGameplayEventAbilities(eventData->eventTag);
    const std::shared_ptr<AbilitySystemComponent> self = impl_->self();
    std::vector<std::shared_ptr<GameplayAbilityResult>> results;
    results.reserve(matches.size());
    for (const std::shared_ptr<GameplayAbilitySpec>& spec : matches) {
        std::shared_ptr<GameplayAbilityResult> result =
            spec->ability->canActivate(self, eventData);
        if (result == nullptr) {
            throw std::invalid_argument(
                "Gameplay Ability gate must return GameplayAbilityResult");
        }
        if (result->ok) {
            result = spec->ability->activate(self, eventData);
            if (result == nullptr) {
                throw std::invalid_argument(
                    "Gameplay Ability must return GameplayAbilityResult");
            }
        }
        results.push_back(std::move(result));
    }
    return results;
}

bool AbilitySystemComponent::validateGameplayEffectSpec(
    const std::shared_ptr<GameplayEffectSpec>& spec) const {
    return ludork::global::ability_system_impl::validateGameplayEffectSpec(
        impl_->state, spec);
}

std::optional<int> AbilitySystemComponent::applyGameplayEffectSpec(
    const std::shared_ptr<GameplayEffectSpec>& spec) {
    return ludork::global::ability_system_impl::applyGameplayEffectSpec(
        impl_->state, spec);
}

bool AbilitySystemComponent::removeActiveGameplayEffect(
    int handle, std::optional<int> stacks) {
    return ludork::global::ability_system_impl::removeActiveGameplayEffect(
        impl_->state, handle, stacks);
}

int AbilitySystemComponent::getActiveEffectStacks(
    const std::string& effectID) const {
    return ludork::global::ability_system_impl::getActiveEffectStacks(
        impl_->state, effectID);
}

std::vector<std::shared_ptr<ActiveGameplayEffect>>
AbilitySystemComponent::getActiveGameplayEffects() const {
    return ludork::global::ability_system_impl::getActiveGameplayEffects(
        impl_->state);
}

bool AbilitySystemComponent::hasMatchingGameplayTag(
    const std::string& tag) const {
    return ludork::global::ability_system_impl::hasMatchingGameplayTag(
        impl_->state, tag);
}

int AbilitySystemComponent::getRevision() const {
    return ludork::global::ability_system_impl::getRevision(impl_->state);
}

void AbilitySystemComponent::onAttributeWrite(const std::string& name,
                                              const RuntimeValue& oldValue,
                                              const RuntimeValue& newValue) {
    if (impl_->state.internalAttributeWrite) {
        return;
    }
    ludork::global::ability_system_impl::requireNumericAttribute(impl_->state,
                                                                 name);
    static_cast<void>(ludork::global::ability_system_impl::validateNumeric(
        impl_->state, name, newValue, "Numeric attribute assignment"));
    ludork::global::ability_system_impl::onAttributeWrite(
        impl_->state, name,
        ludork::global::ability_system_impl::attributeNumber(oldValue),
        ludork::global::ability_system_impl::attributeNumber(newValue));
}
