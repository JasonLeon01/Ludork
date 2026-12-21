#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include "Actor/ActorBatchRendererImpl.hpp"
#include <Graphics/Materials/MaterialResource.hpp>
#include <LudorkGenerated/Shaders/Preview.hpp>
#include <Runtime/AssetInputStream.hpp>

#include "Protocol/FrameFiles.hpp"
#include "Protocol/PreviewProtocol.hpp"
#include "Rendering/PixelConversion.hpp"

#include <Runtime/AssetPath.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ludork::preview_host {
namespace {

actor_batch_detail::FileStamp fileStamp(const std::string& path) {
    const auto stat = ludork::engine::materials::MaterialResource::
        ScopedOverrides::textureStat(path);
    if (!stat.has_value() || stat->directory) {
        return {};
    }
    return {true, stat->size, stat->modificationTime};
}

std::string projectAssetPath(const std::string& value,
                             const std::string& source) {
    if (value.empty()) {
        throw std::invalid_argument(source + " cannot be empty");
    }
    static_cast<void>(ludork::runtime::AssetPath::parse(value));
    return value;
}

std::string actorTexturePath(const std::string& value) {
    return projectAssetPath(value, "Actor texturePath");
}

}  // namespace

void ActorBatchRenderer::Impl::reset(const std::filesystem::path& projectPath) {
    static_cast<void>(projectPath);
    textures_.clear();
    materials_.clear();
    pageBuffers_.clear();
    errorShader_.reset();
}

RuntimeData ActorBatchRenderer::Impl::render(const RuntimeData::Map& request,
                                             FrameFiles& frameFiles) {
    const runtime::StructuredArchive::Reader input(request,
                                                   "Actor render request");
    const auto generation = input.required<std::int64_t>("generation");
    const auto time = input.required<float>("time");
    const RuntimeData::Array& itemValues =
        ludork::runtime::value_reader::requireArray(
            ludork::runtime::value_reader::requireValue(request, "items",
                                                        "Actor render request"),
            "Actor render request.items");
    std::vector<PackedActorVisual> visuals;
    visuals.reserve(itemValues.size());
    for (std::size_t index = 0; index < itemValues.size(); ++index) {
        visuals.push_back(parseVisual(itemValues[index], index));
    }
    std::stable_sort(
        visuals.begin(), visuals.end(),
        [](const PackedActorVisual& left, const PackedActorVisual& right) {
            return left.visual.id < right.visual.id;
        });
    const unsigned int limit =
        std::min(maximumAtlasSize, sf::Texture::getMaximumSize());
    if (limit <= atlasGutter * 2) {
        throw std::runtime_error(
            "OpenGL maximum texture size cannot hold an actor atlas");
    }
    std::vector<AtlasLayout> layouts = pack(visuals, limit);
    pageBuffers_.resize(layouts.size());
    std::vector<std::vector<std::uint8_t>> pagePixels;
    pagePixels.reserve(layouts.size());
    for (std::size_t pageIndex = 0; pageIndex < layouts.size(); ++pageIndex) {
        pagePixels.push_back(
            renderPage(layouts[pageIndex], visuals, pageIndex, time));
    }
    std::vector<std::uint8_t> sharedPixels;
    for (const auto& pixels : pagePixels) {
        sharedPixels.insert(sharedPixels.end(), pixels.begin(), pixels.end());
    }
    const auto& framePath = frameFiles.write(sharedPixels);
    RuntimeData::Array pages;
    pages.reserve(layouts.size());
    std::int64_t offset = 0;
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        RuntimeData::Map page;
        writeFrameFields(page, layouts[i].size.x, layouts[i].size.y, framePath,
                         offset);
        pages.emplace_back(std::move(page));
        offset += static_cast<std::int64_t>(pagePixels[i].size());
    }
    RuntimeData::Array items;
    items.reserve(visuals.size());
    for (const PackedActorVisual& visual : visuals) {
        RuntimeData::Map item;
        const runtime::StructuredArchive::Writer writer(item, "Actor frame");
        writer.field("id", visual.visual.id);
        writer.field("page", visual.page);
        writer.field("x", visual.position.x);
        writer.field("y", visual.position.y);
        writer.field("width",
                     visual.visual.textureRect.size.x + visual.padding.x * 2);
        writer.field("height",
                     visual.visual.textureRect.size.y + visual.padding.y * 2);
        writer.field("offsetX", -static_cast<std::int64_t>(visual.padding.x));
        writer.field("offsetY", -static_cast<std::int64_t>(visual.padding.y));
        writer.field("materialError", visual.materialError);
        writer.field("error", visual.error);
        items.emplace_back(std::move(item));
    }
    return RuntimeData(object({
        {"type", RuntimeData(generated::editor::PreviewActorFrame)},
        {"generation", RuntimeData(generation)},
        {"pixelFormat", RuntimeData(preview_pixels::Format)},
        {"pages", RuntimeData(std::move(pages))},
        {"items", RuntimeData(std::move(items))},
    }));
}

ActorBatchRenderer::Impl::PackedActorVisual
ActorBatchRenderer::Impl::parseVisual(const RuntimeData& value,
                                      std::size_t index) const {
    const std::string source =
        "Actor render request.items[" + std::to_string(index) + "]";
    const runtime::StructuredArchive::Reader item(
        runtime::value_reader::requireMap(value, source), source);
    const auto rect = item.record("textureRect");
    const auto width = rect.required<int>("width");
    const auto height = rect.required<int>("height");
    if (width <= 0 || height <= 0) {
        throw std::invalid_argument(source +
                                    ".textureRect must have positive size");
    }
    auto material = item.valueOr<std::string>("material", {});
    auto parameters = item.valueOr<RuntimeData::Map>("materialParameters", {});
    actor_batch_detail::ActorVisualRequest visual{
        item.required<std::string>("id"),
        actorTexturePath(item.required<std::string>("texturePath")),
        sf::IntRect({rect.required<int>("x"), rect.required<int>("y")},
                    {width, height}),
        std::move(material),
        std::move(parameters),
        {}};
    PackedActorVisual packed;
    packed.visual = std::move(visual);
    try {
        item.optional("surfaceProperties", packed.visual.surfaceProperties);
        packed.material = ludork::engine::materials::MaterialResource::load(
            packed.visual.material);
        packed.material->validateParameters(packed.visual.materialParameters);
        const sf::Vector2f offset = packed.material->maximumVertexOffset();
        if (offset.x > maximumAtlasSize || offset.y > maximumAtlasSize) {
            throw std::invalid_argument(
                "Actor material displacement exceeds the maximum atlas size");
        }
        packed.padding = {static_cast<unsigned int>(std::ceil(offset.x)),
                          static_cast<unsigned int>(std::ceil(offset.y))};
    } catch (const std::exception& exception) {
        packed.materialError = true;
        packed.error = exception.what();
    }
    return packed;
}

std::vector<ActorBatchRenderer::Impl::AtlasLayout>
ActorBatchRenderer::Impl::pack(std::vector<PackedActorVisual>& visuals,
                               unsigned int limit) const {
    std::vector<AtlasLayout> pages;
    if (visuals.empty()) {
        return pages;
    }
    pages.emplace_back();
    unsigned int x = atlasGutter;
    unsigned int y = atlasGutter;
    unsigned int rowHeight = 0;
    for (std::size_t index = 0; index < visuals.size(); ++index) {
        PackedActorVisual& visual = visuals[index];
        const unsigned int width =
            static_cast<unsigned int>(visual.visual.textureRect.size.x) +
            visual.padding.x * 2;
        const unsigned int height =
            static_cast<unsigned int>(visual.visual.textureRect.size.y) +
            visual.padding.y * 2;
        if (width + atlasGutter * 2 > limit ||
            height + atlasGutter * 2 > limit) {
            throw std::invalid_argument(
                "Actor frame is larger than the maximum atlas page");
        }
        if (x + width + atlasGutter > limit) {
            x = atlasGutter;
            y += rowHeight + atlasGutter;
            rowHeight = 0;
        }
        if (y + height + atlasGutter > limit) {
            pages.emplace_back();
            x = atlasGutter;
            y = atlasGutter;
            rowHeight = 0;
        }
        AtlasLayout& page = pages.back();
        visual.page = pages.size() - 1;
        visual.position = {x, y};
        page.visualIndices.push_back(index);
        page.size.x = std::max(page.size.x, x + width + atlasGutter);
        page.size.y = std::max(page.size.y, y + height + atlasGutter);
        x += width + atlasGutter;
        rowHeight = std::max(rowHeight, height);
    }
    return pages;
}

std::vector<std::uint8_t> ActorBatchRenderer::Impl::renderPage(
    const AtlasLayout& layout, std::vector<PackedActorVisual>& visuals,
    std::size_t pageIndex, float time) {
    sf::RenderTexture& target = pageBuffer(layout.size, pageIndex);
    target.setSmooth(false);
    target.clear(sf::Color::Transparent);
    for (const std::size_t index : layout.visualIndices) {
        renderVisual(target, visuals[index], time);
    }
    target.display();
    const sf::Image image = target.getTexture().copyToImage();
    return premultipliedBgraFromStraightRgba(image, layout.size);
}

sf::RenderTexture& ActorBatchRenderer::Impl::pageBuffer(
    const sf::Vector2u& size, std::size_t pageIndex) {
    std::unique_ptr<sf::RenderTexture>& buffer = pageBuffers_[pageIndex];
    if (buffer == nullptr || buffer->getSize() != size) {
        buffer = std::make_unique<sf::RenderTexture>(size);
        buffer->setSmooth(false);
    }
    return *buffer;
}

void ActorBatchRenderer::Impl::renderVisual(sf::RenderTexture& target,
                                            PackedActorVisual& packed,
                                            float time) {
    const TextureCacheEntry& textureEntry =
        loadTexture(packed.visual.texturePath);
    if (textureEntry.texture == nullptr) {
        packed.error = textureEntry.error;
        return;
    }
    const sf::Vector2u textureSize = textureEntry.texture->getSize();
    const sf::IntRect& rect = packed.visual.textureRect;
    if (rect.position.x < 0 || rect.position.y < 0 ||
        static_cast<unsigned int>(rect.position.x + rect.size.x) >
            textureSize.x ||
        static_cast<unsigned int>(rect.position.y + rect.size.y) >
            textureSize.y) {
        packed.error = "Actor textureRect is outside the texture";
        return;
    }
    const sf::Vector2u sourcePosition = packed.position + packed.padding;
    if (packed.materialError) {
        drawError(target, *textureEntry.texture, rect, sourcePosition);
        return;
    }
    sf::Sprite source(*textureEntry.texture, rect);
    source.setPosition(sf::Vector2f(sourcePosition));
    try {
        ludork::engine::materials::MaterialProgramCache::Context context;
        context.surfaceProperties = packed.visual.surfaceProperties;
        context.textureSize = textureSize;
        context.textureRect = rect;
        context.time = time;
        context.worldTransform = source.getTransform();
        context.targetSize = target.getSize();
        const std::shared_ptr<sf::Shader> program = materials_.bind(
            *packed.material, packed.visual.materialParameters,
            ludork::engine::materials::MaterialCompiler::Pass::Color, context);
        sf::RenderStates states(sf::BlendNone);
        states.shader = program.get();
        target.draw(source, states);
    } catch (const std::exception& exception) {
        packed.materialError = true;
        packed.error = exception.what();
        drawError(target, *textureEntry.texture, rect, sourcePosition);
    }
}

const ActorBatchRenderer::Impl::TextureCacheEntry&
ActorBatchRenderer::Impl::loadTexture(const std::string& path) {
    const std::string& key = path;
    const actor_batch_detail::FileStamp stamp = fileStamp(key);
    const auto iterator = textures_.find(key);
    if (iterator != textures_.end() && iterator->second.stamp == stamp) {
        return iterator->second;
    }
    TextureCacheEntry entry;
    entry.stamp = stamp;
    if (!stamp.exists) {
        entry.error = "Texture file not found: " + key;
    } else {
        std::unique_ptr<ludork::runtime::AssetInputStream> stream =
            ludork::runtime::assetStore().open(key);
        entry.texture = std::make_shared<sf::Texture>();
        if (!entry.texture->loadFromStream(*stream, false)) {
            entry.texture.reset();
            entry.error = "Texture load failed: " + key;
        } else {
            entry.texture->setSmooth(false);
        }
    }
    return textures_.insert_or_assign(key, std::move(entry)).first->second;
}

sf::Shader& ActorBatchRenderer::Impl::requireErrorShader() {
    if (errorShader_ == nullptr) {
        errorShader_ = std::make_shared<sf::Shader>();
        if (!errorShader_->loadFromMemory(
                generated::shaders::Preview::ActorMaterialErrorFragment,
                sf::Shader::Type::Fragment)) {
            errorShader_.reset();
            throw std::runtime_error(
                "Failed to compile actor material error renderer");
        }
    }
    return *errorShader_;
}

void ActorBatchRenderer::Impl::drawError(sf::RenderTexture& target,
                                         const sf::Texture& texture,
                                         const sf::IntRect& rect,
                                         const sf::Vector2u& position) {
    sf::Sprite source(texture, rect);
    source.setPosition(sf::Vector2f(position));
    sf::Shader& shader = requireErrorShader();
    shader.setUniform("texture", sf::Shader::CurrentTexture);
    sf::RenderStates states(sf::BlendNone);
    states.shader = &shader;
    target.draw(source, states);
}

ActorBatchRenderer::ActorBatchRenderer() : impl_(std::make_unique<Impl>()) {}

ActorBatchRenderer::~ActorBatchRenderer() = default;

void ActorBatchRenderer::reset(const std::filesystem::path& projectPath) {
    impl_->reset(projectPath);
}

RuntimeData ActorBatchRenderer::render(const RuntimeData::Map& request,
                                       FrameFiles& frameFiles) {
    return impl_->render(request, frameFiles);
}

}  // namespace ludork::preview_host
