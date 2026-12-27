#include <Graphics/InstancedSpriteBatch.hpp>
#include "InstancedSpriteBatchImpl.hpp"

#include <Graphics/Materials/MaterialResource.hpp>
#include <Utils/Render.hpp>
#include <SFML/Graphics/Transformable.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

constexpr std::array<unsigned int, 6> corners{0, 1, 2, 2, 1, 3};
constexpr std::size_t texelsPerSprite = 2;
constexpr std::size_t channels = 4;
constexpr std::size_t maximumSpriteCount =
    std::numeric_limits<unsigned int>::max() /
    (corners.size() * sizeof(sf::Vertex));

sf::FloatRect combined(const sf::FloatRect& a, const sf::FloatRect& b) {
    if (a.size == sf::Vector2f{}) {
        return b;
    }
    if (b.size == sf::Vector2f{}) {
        return a;
    }
    const sf::Vector2f first{std::min(a.position.x, b.position.x),
                             std::min(a.position.y, b.position.y)};
    const sf::Vector2f maxA = a.position + a.size;
    const sf::Vector2f maxB = b.position + b.size;
    const sf::Vector2f last{std::max(maxA.x, maxB.x), std::max(maxA.y, maxB.y)};
    return {first, last - first};
}

sf::Vector2u dataSize(std::size_t slots, unsigned int limit) {
    const std::size_t width = std::min<std::size_t>(
        slots * texelsPerSprite, limit - limit % texelsPerSprite);
    if (!width || (slots * texelsPerSprite + width - 1) / width > limit ||
        slots > (std::size_t{1} << std::numeric_limits<float>::digits)) {
        throw std::length_error(
            "Instanced sprite data exceeds the graphics device limits");
    }
    return {static_cast<unsigned int>(width),
            static_cast<unsigned int>((slots * texelsPerSprite + width - 1) /
                                      width)};
}

}  // namespace

sf::Transform spriteInstanceTransform(const SpriteInstance& instance) {
    sf::Transformable transform;
    transform.setPosition(instance.position);
    transform.setOrigin(instance.origin);
    transform.setScale(instance.scale);
    transform.setRotation(sf::degrees(instance.rotation));
    return transform.getTransform();
}

InstancedSpriteBatch::InstancedSpriteBatch()
    : impl_(std::make_unique<Impl>()) {}
InstancedSpriteBatch::~InstancedSpriteBatch() = default;

const InstancedSpriteBatch::Statistics& InstancedSpriteBatch::statistics()
    const noexcept {
    return impl_->stats;
}

void InstancedSpriteBatch::reset(std::span<const SpriteInstance> instances) {
    resize(instances.size());
    update(0, instances);
}

void InstancedSpriteBatch::resize(std::size_t count) {
    const std::size_t previous = impl_->sprites.size();
    if (previous == count) {
        return;
    }
    if (!count) {
        impl_ = std::make_unique<Impl>();
        return;
    }
    if (count > maximumSpriteCount) {
        throw std::length_error("Instanced sprite vertex buffer is too large");
    }
    impl_->sprites.resize(count);
    impl_->changed.push_back(
        {std::min(previous, count), std::max(previous, count)});
    if (impl_->changed.size() > count) {
        Impl::merge(impl_->changed);
    }
}

void InstancedSpriteBatch::update(std::size_t first,
                                  std::span<const SpriteInstance> changed) {
    if (first > impl_->sprites.size() ||
        changed.size() > impl_->sprites.size() - first) {
        throw std::out_of_range("Invalid instanced sprite update range");
    }
    for (const auto& sprite : changed) {
        auto& destination = impl_->sprites[first];
        if (destination != sprite) {
            destination = sprite;
            Impl::mark(impl_->changed, first);
        }
        ++first;
    }
    // A hidden owner can keep receiving edits without a draw to flush them.
    if (impl_->changed.size() > impl_->sprites.size()) {
        Impl::merge(impl_->changed);
    }
}

void InstancedSpriteBatch::Impl::mark(std::vector<Range>& ranges,
                                      std::size_t index) {
    if (!ranges.empty() && ranges.back().first <= index &&
        index <= ranges.back().end) {
        ranges.back().end = std::max(ranges.back().end, index + 1);
    } else {
        ranges.push_back({index, index + 1});
    }
}

void InstancedSpriteBatch::Impl::merge(std::vector<Range>& ranges) {
    if (ranges.size() < 2) {
        return;
    }
    std::sort(ranges.begin(), ranges.end(), [](Range a, Range b) {
        return a.first < b.first;
    });
    std::size_t last = 0;
    for (std::size_t index = 1; index < ranges.size(); ++index) {
        if (ranges[index].first <= ranges[last].end) {
            ranges[last].end = std::max(ranges[last].end, ranges[index].end);
        } else {
            ranges[++last] = ranges[index];
        }
    }
    ranges.resize(last + 1);
}

void InstancedSpriteBatch::Impl::applyCover(std::span<const std::size_t> slots,
                                            std::uint8_t alpha) {
    if (alpha == coverAlpha && std::equal(slots.begin(), slots.end(),
                                          covered.begin(), covered.end())) {
        return;
    }
    // Both lists are sorted in drawing order. Only a transition changes
    // the stored vertex alpha. Authored colours remain untouched.
    auto old = covered.begin();
    auto next = slots.begin();
    while (old != covered.end() || next != slots.end()) {
        if (next == slots.end() || (old != covered.end() && *old < *next)) {
            mark(changed, *old++);
        } else if (old == covered.end() || *next < *old) {
            mark(changed, *next++);
        } else {
            if (alpha != coverAlpha) {
                mark(changed, *old);
            }
            ++old;
            ++next;
        }
    }
    covered.assign(slots.begin(), slots.end());
    coverAlpha = alpha;
}

void InstancedSpriteBatch::Impl::build(std::size_t index) {
    auto& box = bounds[bounds.size() / 2 + index];
    if (index >= sprites.size()) {
        box = {};
        return;
    }
    const auto& instance = sprites[index];
    auto* output = &vertices[index * corners.size()];
    if (!instance.visible || instance.color.a == 0 || instance.scale.x == 0 ||
        instance.scale.y == 0) {
        std::fill_n(output, corners.size(),
                    sf::Vertex{{}, sf::Color::Transparent, {}});
        mark(vertexUploads, index);
        box = {};
        return;
    }
    const sf::IntRect frame = instance.textureRect == sf::IntRect{}
                                  ? sf::IntRect{{}, sf::Vector2i(atlasSize)}
                                  : instance.textureRect;
    const sf::Vector2f start(frame.position);
    const sf::Vector2f extent(frame.size);
    const sf::Vector2f size(std::abs(extent.x), std::abs(extent.y));
    const sf::Transform transform = spriteInstanceTransform(instance);
    box = transform.transformRect({-maximumOffset, size + maximumOffset * 2.f});

    if (usesData) {
        const float* matrix = transform.getMatrix();
        // Each record contains the signed atlas frame and the two axes that
        // map local shader displacement into the owning Actor's space.
        const std::array<float, channels * texelsPerSprite> record{
            start.x,   start.y,   extent.x,  extent.y,
            matrix[0], matrix[1], matrix[4], matrix[5]};
        auto* stored = records.data() + index * record.size();
        if (!std::equal(record.begin(), record.end(), stored)) {
            std::copy(record.begin(), record.end(), stored);
            mark(recordUploads, index);
        }
    }
    sf::Color tint = instance.color;
    if (std::binary_search(covered.begin(), covered.end(), index)) {
        tint.a = static_cast<std::uint8_t>((tint.a * coverAlpha + 127) / 255);
    }
    std::array<sf::Vertex, 4> quad;
    for (unsigned int corner = 0; corner < quad.size(); ++corner) {
        const sf::Vector2f uv{static_cast<float>(corner >> 1),
                              static_cast<float>(corner & 1)};
        const sf::Vector2f sample =
            usesData ? sf::Vector2f{static_cast<float>(index),
                                    static_cast<float>(corner)}
                     : start + uv.componentWiseMul(extent);
        quad[corner] = {transform.transformPoint(uv.componentWiseMul(size)),
                        tint, sample};
    }
    if (usesData &&
        std::equal(corners.begin(), corners.end(), output,
                   [&quad](unsigned int corner, const sf::Vertex& stored) {
                       const sf::Vertex& next = quad[corner];
                       return next.position == stored.position &&
                              next.color == stored.color &&
                              next.texCoords == stored.texCoords;
                   })) {
        return;
    }
    mark(vertexUploads, index);
    for (auto corner : corners) {
        *output++ = quad[corner];
    }
}

void InstancedSpriteBatch::Impl::prepare(sf::Vector2u size, sf::Vector2f offset,
                                         bool useData) {
    const std::size_t count = sprites.size();
    // The leaves follow instance order. Updating one quad only touches its
    // ancestors, even if the previous outermost sprite moves inward.
    if (size != atlasSize || maximumOffset != offset || usesData != useData ||
        count > bounds.size() / 2) {
        atlasSize = size;
        maximumOffset = offset;
        usesData = useData;
        if (!usesData) {
            data.reset();
            recordUploads.clear();
        }
        bounds.assign(2 * std::bit_ceil(count), {});
        changed.assign(1, {0, count});
    }
    if (changed.empty()) {
        return;
    }
    vertices.resize(count * corners.size());
    records.resize(usesData ? count * channels * texelsPerSprite : 0);
    merge(changed);
    const std::size_t slots = bounds.size() / 2;
    for (Range range : changed) {
        range.end = std::min(range.end, slots);
        if (range.first >= range.end) {
            continue;
        }
        for (std::size_t index = range.first; index < range.end; ++index) {
            build(index);
        }
        std::size_t left = slots + range.first;
        std::size_t right = slots + range.end - 1;
        while (left > 1) {
            left /= 2;
            right /= 2;
            for (std::size_t node = left; node <= right; ++node) {
                bounds[node] = combined(bounds[2 * node], bounds[2 * node + 1]);
            }
        }
    }
    merge(vertexUploads);
    merge(recordUploads);
    changed.clear();
}

sf::FloatRect InstancedSpriteBatch::localBounds() const {
    if (!texture || impl_->sprites.empty()) {
        return {};
    }
    using ludork::engine::materials::MaterialProgramCache;
    impl_->prepare(
        texture->getSize(),
        materialResource ? materialResource->maximumVertexOffset()
                         : sf::Vector2f{},
        materialResource &&
            MaterialProgramCache::needsSpriteInstanceData(*materialResource));
    return impl_->bounds[1];
}

void InstancedSpriteBatch::Impl::uploadRecords(Range range) {
    const auto width = data->getSize().x;
    std::size_t first = range.first * texelsPerSprite;
    const std::size_t end = range.end * texelsPerSprite;
    while (first < end) {
        const auto x = static_cast<unsigned int>(first % width);
        const auto y = static_cast<unsigned int>(first / width);
        const auto columns = static_cast<unsigned int>(
            std::min<std::size_t>(width - x, end - first));
        const auto rows = columns == width
                              ? static_cast<unsigned int>((end - first) / width)
                              : 1u;
        if (!data->uploadFloats(records.data() + first * channels,
                                {columns, rows}, {x, y})) {
            throw std::runtime_error("Failed to upload instanced sprite data");
        }
        first += columns * rows;
        stats.uploadedTexels += columns * rows;
    }
}

void InstancedSpriteBatch::Impl::upload() {
    if (vertexUploads.empty() && recordUploads.empty()) {
        return;
    }
    const std::size_t count = sprites.size();
    const std::size_t slots = bounds.size() / 2;
    if (buffer.getVertexCount() < count * corners.size()) {
        if (!buffer.create(std::min(slots, maximumSpriteCount) *
                           corners.size())) {
            throw std::runtime_error(
                "Failed to create instanced sprite vertex buffer");
        }
        vertexUploads.assign(1, {0, count});
    }
    if (usesData && (!data || count * texelsPerSprite >
                                  static_cast<std::size_t>(data->getSize().x) *
                                      data->getSize().y)) {
        const auto device = sf::rhi::getDevice();
        if (!device || !device->capabilities().floatTextures) {
            throw std::runtime_error(
                "This sprite material requires floating-point data textures");
        }
        data = device->createFloatTexture(
            dataSize(slots, device->capabilities().maximumTextureSize));
        if (!data) {
            throw std::runtime_error(
                "Failed to allocate instanced sprite data texture");
        }
        recordUploads.assign(1, {0, count});
    }
    for (Range range : vertexUploads) {
        range.end = std::min(range.end, count);
        if (range.first >= range.end) {
            continue;
        }
        const auto first =
            static_cast<unsigned int>(range.first * corners.size());
        const std::size_t length = (range.end - range.first) * corners.size();
        if (!buffer.update(&vertices[first], length, first)) {
            throw std::runtime_error(
                "Failed to update instanced sprite vertices");
        }
        stats.uploadedVertices += length;
    }
    for (Range range : recordUploads) {
        range.end = std::min(range.end, count);
        if (range.first < range.end) {
            uploadRecords(range);
        }
    }
    vertexUploads.clear();
    recordUploads.clear();
}

void InstancedSpriteBatch::draw(
    sf::RenderTarget& target, sf::RenderStates states,
    ludork::engine::materials::MaterialProgramCache& programs,
    ludork::engine::materials::MaterialProgramCache::Context context,
    std::span<const std::size_t> coveredSlots, std::uint8_t coverAlpha) {
    using namespace ludork::engine::materials;
    impl_->stats = {};
    if (context.tint.a == 0 || context.surfaceProperties.opacity <= 0.f) {
        return;
    }
    impl_->applyCover(coveredSlots, coverAlpha);
    const auto bounds = localBounds();
    if (bounds.size == sf::Vector2f{} ||
        !intersectsCamera(bounds,
                          target.getView().getTransform() * states.transform)) {
        return;
    }
    impl_->upload();
    const auto material = materialResource
                              ? materialResource
                              : MaterialResource::defaultMaterial();
    context.textureSize = texture->getSize();
    context.textureRect = {{}, sf::Vector2i(context.textureSize)};
    context.targetSize = target.getSize();
    context.worldTransform = states.transform;
    context.instanceData = impl_->data;
    const auto program = programs.bind(*material, materialParameters,
                                       MaterialCompiler::Pass::Color, context);
    states.texture = texture.get();
    states.coordinateType = sf::CoordinateType::Pixels;
    states.shader = program.get();
    target.draw(impl_->buffer, 0, impl_->vertices.getVertexCount(), states);
    ++impl_->stats.drawCalls;
}
