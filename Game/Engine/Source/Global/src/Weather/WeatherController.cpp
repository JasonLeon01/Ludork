#include <ScreenEffects.hpp>
#include <Weather/WeatherController.hpp>

#include <Camera.hpp>
#include <BuiltinShaderCache.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace {

const sf::Color StormFlashColour{210, 220, 255, 120};

WeatherType checkedWeatherType(WeatherType value) {
    switch (value) {
        case WeatherType::NONE:
        case WeatherType::RAIN:
        case WeatherType::STORM:
        case WeatherType::SNOW:
            return value;
    }
    throw std::invalid_argument("unsupported weather type");
}
}  // namespace

WeatherType WeatherController::weatherType_ = WeatherType::NONE;
float WeatherController::power_ = 0.0f;
float WeatherController::maxCount_ = DefaultParticleCount;
float WeatherController::time_ = 0.0f;
float WeatherController::stormFlashCooldown_ = 0.0f;
std::shared_ptr<sf::Shader> WeatherController::weatherShader_;
std::mt19937 WeatherController::random_{std::random_device{}()};

void WeatherController::setWeather(WeatherType weatherType, float power,
                                   int maxCount) {
    clearWeather();
    weatherType_ = checkedWeatherType(weatherType);
    power_ = std::clamp(std::floor(power), 0.0f, MaximumPower);
    maxCount_ =
        static_cast<float>(std::clamp(maxCount, 0, MaximumParticleCount));
    if (weatherType_ == WeatherType::NONE || power_ <= 0.0f) {
        weatherType_ = WeatherType::NONE;
        return;
    }
    ensureShader();
}

void WeatherController::clearWeather() {
    weatherType_ = WeatherType::NONE;
    power_ = 0.0f;
}

void WeatherController::shutdown() noexcept {
    clearWeather();
    weatherShader_.reset();
    time_ = 0.0f;
    stormFlashCooldown_ = 0.0f;
}

void WeatherController::update(float deltaTime) {
    if (weatherType_ == WeatherType::NONE || power_ <= 0.0f) {
        return;
    }
    time_ += deltaTime;
    if (weatherType_ != WeatherType::STORM) {
        return;
    }
    stormFlashCooldown_ = std::max(0.0f, stormFlashCooldown_ - deltaTime);
    if (stormFlashCooldown_ <= 0.0f &&
        randomUnit() < StormFlashChancePerUpdate * (power_ / MaximumPower)) {
        ScreenEffects::flashScreen(StormFlashColour,
                                   MinimumStormFlashDuration +
                                       randomUnit() * StormFlashDurationSpread);
        stormFlashCooldown_ =
            MinimumStormFlashCooldown + randomUnit() * StormFlashCooldownSpread;
    }
}

void WeatherController::drawShaderOverlay(Camera& camera) {
    if (weatherType_ == WeatherType::NONE || power_ <= 0.0f) {
        return;
    }
    drawShaderOverlayTo(*camera.getRenderTexture());
}

void WeatherController::drawShaderOverlayTo(sf::RenderTexture& renderTexture) {
    const sf::Vector2f size(renderTexture.getSize());
    const std::array<sf::Vertex, 4> quad{
        {{{0.0f, 0.0f}}, {{0.0f, size.y}}, {{size.x, 0.0f}}, {size}}};
    weatherShader_->setUniform("texSize", size);
    weatherShader_->setUniform("time", time_);
    weatherShader_->setUniform(
        "weatherType", static_cast<float>(static_cast<int>(weatherType_)));
    weatherShader_->setUniform("power", power_ / MaximumPower);
    weatherShader_->setUniform(
        "maxScale",
        std::max(MinimumParticleScale, maxCount_ / DefaultParticleCount));
    const sf::View savedView = renderTexture.getView();
    renderTexture.setView(renderTexture.getDefaultView());
    sf::RenderStates states(sf::BlendAdd);
    states.shader = weatherShader_.get();
    if (weatherType_ == WeatherType::STORM) {
        weatherShader_->setUniform("stormTintPass", true);
        states.blendMode = sf::BlendMultiply;
        renderTexture.draw(quad.data(), quad.size(),
                           sf::PrimitiveType::TriangleStrip, states);
        states.blendMode = sf::BlendAdd;
    }
    weatherShader_->setUniform("stormTintPass", false);
    renderTexture.draw(quad.data(), quad.size(),
                       sf::PrimitiveType::TriangleStrip, states);
    renderTexture.setView(savedView);
    renderTexture.display();
}

WeatherType WeatherController::getWeatherType() {
    return weatherType_;
}

void WeatherController::ensureShader() {
    if (weatherShader_ != nullptr) {
        return;
    }
    weatherShader_ = ludork::global::loadBuiltinShader(
        ludork::runtime::graphics::BuiltinShaders::Kind::Weather);
}

float WeatherController::randomUnit() {
    return std::uniform_real_distribution<float>(0.0f, 1.0f)(random_);
}
