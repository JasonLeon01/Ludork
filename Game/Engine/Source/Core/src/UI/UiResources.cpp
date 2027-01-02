#include <UI/UiResources.hpp>

#include "FontResource.hpp"
#include <Runtime/AssetStore.hpp>
#include <Runtime/ConcurrentResourceCache.hpp>
#include <UI/UIState.hpp>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace {

using ludork::engine::FontResource;
using FontCache =
    ludork::runtime::ConcurrentResourceCache<const FontResource::PackedData>;
std::atomic<std::size_t> packedFontBytes{0};

std::shared_ptr<FontCache> fontCache(const std::weak_ptr<const void>& archive) {
    static std::mutex mutex;
    static std::weak_ptr<const void> current;
    static std::shared_ptr<FontCache> cache;
    const std::lock_guard lock(mutex);
    if (!cache || current.owner_before(archive) ||
        archive.owner_before(current)) {
        cache = std::make_shared<FontCache>();
        current = archive;
    }
    return cache;
}

}  // namespace

ludork::engine::FontResource::PackedData::PackedData(
    runtime::AssetInputStream& stream, const std::string& path)
    : bytes(stream.getSize().value()) {
    if (stream.read(bytes.data(), bytes.size()) != bytes.size()) {
        throw std::runtime_error("Failed to read complete asset: " + path);
    }
    packedFontBytes.fetch_add(bytes.capacity(), std::memory_order_relaxed);
}

ludork::engine::FontResource::PackedData::~PackedData() {
    packedFontBytes.fetch_sub(bytes.capacity(), std::memory_order_relaxed);
}

std::shared_ptr<sf::Font> UiResources::loadFont(
    const std::string& assetKey) const {
    auto stream = ludork::runtime::assetStore().prepareStream(assetKey);
    auto owner = std::make_shared<FontResource>();
    const auto archive = stream->archiveIdentity();
    if (!archive.expired()) {
        owner->packed = fontCache(archive)->getOrLoad(assetKey, [&] {
            return std::make_shared<const FontResource::PackedData>(*stream,
                                                                    assetKey);
        });
        const auto& bytes = owner->packed->bytes;
        if (!owner->font.openFromMemory(bytes.data(), bytes.size())) {
            return nullptr;
        }
    } else {
        owner->stream = std::move(stream);
        if (!owner->font.openFromStream(*owner->stream)) {
            return nullptr;
        }
    }
    return std::shared_ptr<sf::Font>(owner, &owner->font);
}

std::size_t UiResources::getPackedFontMemory() const noexcept {
    return packedFontBytes.load(std::memory_order_relaxed);
}

const std::shared_ptr<sf::Font>& UiResources::getDefaultFont() const {
    return defaultFont;
}

void UiResources::clearDefaultFontLayouts() noexcept {
    for (auto& layout : layouts_) {
        layout.reset();
    }
    nextLayout_ = 0;
    layoutFont_.reset();
}

void UiResources::setDefaultFont(std::shared_ptr<sf::Font> font) noexcept {
    if (font != layoutFont_) {
        clearDefaultFontLayouts();
    }
    defaultFont = std::move(font);
}

void UiResources::retainDefaultFontLayout(unsigned int characterSize) {
    if (layoutFont_ != defaultFont) {
        clearDefaultFontLayouts();
        layoutFont_ = defaultFont;
    }
    if (!layoutFont_) {
        return;
    }
    for (const auto& layout : layouts_) {
        if (layout && layout->getCharacterSize() == characterSize) {
            return;
        }
    }
    // SFML shares its shaper weakly per font and size. Keep a short probe
    // alive across map changes without retaining the billboard's text.
    sf::Text probe(*layoutFont_, "0", characterSize);
    static_cast<void>(probe.getShapedGlyphs());
    layouts_[nextLayout_] = std::move(probe);
    nextLayout_ = (nextLayout_ + 1) % layouts_.size();
}

int UiResources::getDefaultFontSize() const {
    return defaultFontSize;
}

void UiResources::setDefaultFontSize(int size) {
    defaultFontSize = std::max(1, size);
}

const std::optional<std::string>& UiResources::getDefaultWindowskinName()
    const {
    return defaultWindowskinName;
}

void UiResources::setDefaultWindowskinName(std::optional<std::string> name) {
    defaultWindowskinName = std::move(name);
}

void UiResources::reset() noexcept {
    setDefaultFont(nullptr);
    defaultFontSize = 32;
    defaultWindowskinName.reset();
}

UiResources& uiResources() {
    static UiResources resources;
    return resources;
}
