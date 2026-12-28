#include "FrameProbe.hpp"

#include <Display.hpp>
#include <Manager/TextureManager.hpp>

namespace ludork::global {

FrameProbe::FrameProbe() noexcept : hooks_(activeProfiler()) {
    mark(ProfilerHooks::Event::Begin);
}

FrameProbe::~FrameProbe() {
    mark(ProfilerHooks::Event::Cancel);
}

void FrameProbe::textureUploadDone() const {
    if (hooks_ != nullptr) {
        mark(ProfilerHooks::Event::TextureUploadDone);
        hooks_->recordTextures(TextureManager::getStatistics());
    }
}

void FrameProbe::resume() {
    if (const auto* hooks = activeProfiler()) {
        hooks->resume();
    }
}

void FrameProbe::finish() {
    if (hooks_ != nullptr) {
        mark(ProfilerHooks::Event::AudioDone);
        hooks_->finish(Display::getFrameRate());
        hooks_ = nullptr;
    }
}

}  // namespace ludork::global
